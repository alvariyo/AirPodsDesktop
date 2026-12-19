// SPDX-License-Identifier: GPL-3.0-or-later
#include "WindowsOutput.h"

#include <algorithm>
#include <cmath>
#include <cwchar>
#include <vector>

#include <Windows.h>
#include <cfgmgr32.h>
#include <endpointvolume.h>
#include <mmdeviceapi.h>
#include <winrt/base.h>
#include <initguid.h>
#include <devpkey.h>

namespace WindowsOutput {
namespace {

std::optional<DEVINST> Node(QString id)
{
    auto path = id.toStdWString();
    DEVINST node{};
    if (CM_Locate_DevNodeW(&node, path.data(), CM_LOCATE_DEVNODE_NORMAL) != CR_SUCCESS)
        return {};
    return node;
}

std::optional<GUID> Container(DEVINST node)
{
    GUID container{};
    DEVPROPTYPE type{};
    ULONG bytes = sizeof(container);
    if (CM_Get_DevNode_PropertyW(
            node, &DEVPKEY_Device_ContainerId, &type, reinterpret_cast<PBYTE>(&container), &bytes,
            0) != CR_SUCCESS ||
        type != DEVPROP_TYPE_GUID || bytes != sizeof(container) ||
        IsEqualGUID(container, GUID_NULL))
        return {};
    return container;
}

std::optional<GUID> Pair(uint64_t address)
{
    if (!address || address > 0xffffffffffffULL)
        return {};
    constexpr ULONG flags = CM_GETIDLIST_FILTER_ENUMERATOR | CM_GETIDLIST_FILTER_PRESENT;
    ULONG chars{};
    if (CM_Get_Device_ID_List_SizeW(&chars, L"BTHENUM", flags) != CR_SUCCESS || !chars)
        return {};
    std::vector<wchar_t> ids(chars);
    if (CM_Get_Device_ID_ListW(L"BTHENUM", ids.data(), chars, flags) != CR_SUCCESS)
        return {};
    const auto prefix =
        QStringLiteral("BTHENUM\\DEV_%1\\").arg(qulonglong(address), 12, 16, QChar('0'));
    for (auto *id = ids.data(); *id; id += std::wcslen(id) + 1) {
        const auto candidate = QString::fromWCharArray(id);
        if (candidate.startsWith(prefix, Qt::CaseInsensitive)) {
            if (const auto node = Node(candidate))
                return Container(*node);
        }
    }
    return {};
}

QString Name(DEVINST node)
{
    wchar_t text[512]{};
    DEVPROPTYPE type{};
    ULONG bytes = sizeof(text);
    if (CM_Get_DevNode_PropertyW(
            node, &DEVPKEY_Device_FriendlyName, &type, reinterpret_cast<PBYTE>(text), &bytes, 0) ==
            CR_SUCCESS &&
        type == DEVPROP_TYPE_STRING)
        return QString::fromWCharArray(text);
    return QStringLiteral("AirPods");
}

QString Id(IMMDevice *device)
{
    LPWSTR raw{};
    if (FAILED(device->GetId(&raw)))
        return {};
    const auto id = QString::fromWCharArray(raw);
    CoTaskMemFree(raw);
    return id;
}

template <typename Visitor>
void Visit(uint64_t address, Visitor visit)
{
    const auto pair = Pair(address);
    if (!pair)
        return;
    winrt::com_ptr<IMMDeviceEnumerator> enumerator;
    if (FAILED(CoCreateInstance(
            __uuidof(MMDeviceEnumerator), nullptr, CLSCTX_INPROC_SERVER,
            __uuidof(IMMDeviceEnumerator), enumerator.put_void())))
        return;
    winrt::com_ptr<IMMDeviceCollection> devices;
    if (FAILED(enumerator->EnumAudioEndpoints(eRender, DEVICE_STATE_ACTIVE, devices.put())))
        return;
    winrt::com_ptr<IMMDevice> current;
    QString preferred;
    if (SUCCEEDED(enumerator->GetDefaultAudioEndpoint(eRender, eMultimedia, current.put())))
        preferred = Id(current.get());
    UINT count{};
    if (FAILED(devices->GetCount(&count)))
        return;
    for (UINT i = 0; i < count; ++i) {
        winrt::com_ptr<IMMDevice> device;
        if (FAILED(devices->Item(i, device.put())))
            continue;
        const auto id = Id(device.get());
        if (id.isEmpty())
            continue;
        const auto node = Node(QStringLiteral("SWD\\MMDEVAPI\\") + id);
        if (!node)
            continue;
        const auto container = Container(*node);
        if (!container || !IsEqualGUID(*pair, *container))
            continue;
        winrt::com_ptr<IAudioEndpointVolume> volume;
        if (FAILED(device->Activate(
                __uuidof(IAudioEndpointVolume), CLSCTX_ALL, nullptr, volume.put_void())))
            continue;
        if (visit(Endpoint{id, Name(*node), id == preferred}, volume.get()))
            break;
    }
}

} // namespace

QVector<Endpoint> List(uint64_t address)
{
    QVector<Endpoint> outputs;
    Visit(address, [&](Endpoint item, IAudioEndpointVolume *audio) {
        float level{};
        BOOL muted{};
        if (SUCCEEDED(audio->GetMasterVolumeLevelScalar(&level)) &&
            SUCCEEDED(audio->GetMute(&muted)))
        {
            item.volume = qRound(level * 100);
            item.muted = muted != FALSE;
            outputs.append(item);
        }
        return false;
    });
    return outputs;
}

bool Change(
    uint64_t address, const QString &id, std::optional<int> volume, std::optional<bool> mute)
{
    if (id.isEmpty() || volume.has_value() == mute.has_value() ||
        (volume && (*volume < 0 || *volume > 100)))
        return false;
    bool updated = false;
    Visit(address, [&](const Endpoint &item, IAudioEndpointVolume *audio) {
        if (item.id != id)
            return false;
        if (volume) {
            float actual{};
            updated = SUCCEEDED(audio->SetMasterVolumeLevelScalar(*volume / 100.f, nullptr)) &&
                      SUCCEEDED(audio->GetMasterVolumeLevelScalar(&actual)) &&
                      std::abs(actual * 100 - *volume) < 1.6f;
        }
        else {
            BOOL actual{};
            updated = SUCCEEDED(audio->SetMute(*mute ? TRUE : FALSE, nullptr)) &&
                      SUCCEEDED(audio->GetMute(&actual)) && (actual != FALSE) == *mute;
        }
        return true;
    });
    return updated;
}

} // namespace WindowsOutput
