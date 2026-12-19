// SPDX-License-Identifier: GPL-3.0-or-later
#include "PortableCompanion.h"

#include <QCoreApplication>
#include <QDir>
#include <QFile>
#include <QUuid>

#include <Windows.h>
#include <ShlObj.h>
#include <winsvc.h>
#include <winver.h>

namespace Portable {
namespace {

QString Bridge()
{
    return QCoreApplication::applicationDirPath() + "/companion/WPods.dll";
}

QString Installed()
{
    PWSTR folder{};
    if (FAILED(SHGetKnownFolderPath(FOLDERID_ProgramFiles, KF_FLAG_DEFAULT, nullptr, &folder)))
        return {};
    QString result = QString::fromWCharArray(folder) + "/WPods";
    CoTaskMemFree(folder);
    return QDir::fromNativeSeparators(result);
}

bool Compatible(const QString &path)
{
    const auto file = QDir::toNativeSeparators(path).toStdWString();
    DWORD unused{};
    const auto size = GetFileVersionInfoSizeW(file.c_str(), &unused);
    if (!size)
        return false;
    QByteArray info(size, '\0');
    if (!GetFileVersionInfoW(file.c_str(), 0, size, info.data()))
        return false;
    VS_FIXEDFILEINFO *version{};
    UINT length{};
    if (!VerQueryValueW(info.data(), L"\\", reinterpret_cast<void **>(&version), &length) ||
        length < sizeof(VS_FIXEDFILEINFO))
        return false;
    return version->dwFileVersionMS == MAKELONG(4, 0) && version->dwFileVersionLS == MAKELONG(0, 5);
}

bool Copy(const QString &source, const QString &dest, bool top = true)
{
    // Do not copy the installed service, installer, drivers or uninstaller.
    if (!QDir().mkpath(dest))
        return false;
    const auto entries = QDir(source).entryInfoList(
        QDir::Dirs | QDir::Files | QDir::NoDotAndDotDot | QDir::NoSymLinks);
    for (const auto &entry : entries) {
        const auto name = entry.fileName();
        const auto path = dest + "/" + name;
        if (entry.isDir()) {
            if (top && name != "models" && name != "web" && name != "locales" && name != "runtimes")
                continue;
            if (entry.isJunction() || !Copy(entry.filePath(), path, false))
                return false;
        }
        else {
            if (top && (name.compare("WPods.dll", Qt::CaseInsensitive) == 0 ||
                        name.startsWith("WPods.Service", Qt::CaseInsensitive)))
                continue;
            if (top && name != "WPods.exe" && name != "WPods.deps.json" &&
                name != "WPods.runtimeconfig.json" && !name.endsWith(".dll", Qt::CaseInsensitive) &&
                !name.endsWith(".tar.gz"))
                continue;
            if (!QFile::copy(entry.filePath(), path))
                return false;
        }
    }
    return true;
}

} // namespace

Companion::~Companion()
{
    Stop();
}

bool Companion::CheckBundle()
{
    return Compatible(Bridge());
}

QString Companion::Availability() const
{
    if (_client.state() != QProcess::NotRunning)
        return "Complemento iniciado. Esperando a que WPods conecte con el mismo par.";
    if (!CheckBundle())
        return "Falta el complemento compatible de WPods 0.4.5.";
    auto scm = OpenSCManagerW(nullptr, nullptr, SC_MANAGER_CONNECT);
    if (!scm)
        return "No se pudo consultar el servicio WPods.";
    auto service = OpenServiceW(scm, L"WPodsService", SERVICE_QUERY_STATUS);
    auto error = GetLastError();
    CloseServiceHandle(scm);
    if (!service)
        return error == ERROR_SERVICE_DOES_NOT_EXIST
                   ? "Complemento incluido. Falta el servicio WPods. Los modos de escucha y los "
                     "sensores no están disponibles."
                   : "No se pudo consultar el servicio WPods.";
    SERVICE_STATUS status{};
    const bool running =
        QueryServiceStatus(service, &status) && status.dwCurrentState == SERVICE_RUNNING;
    CloseServiceHandle(service);
    if (!running)
        return "El servicio WPods está detenido. Comprueba su estado antes de abrir el "
               "complemento.";
    const auto dir = Installed();
    if (dir.isEmpty() || !Compatible(dir + "/WPods.dll") || !QFile::exists(dir + "/WPods.exe"))
        return "El complemento requiere WPods 0.4.5 en Archivos de programa.";
    if (auto mutex = OpenMutexW(SYNCHRONIZE, FALSE, L"Local\\WPods")) {
        CloseHandle(mutex);
        return "Cierra el cliente WPods desde su icono de bandeja. Deja activo el servicio.";
    }
    return {};
}

QString Companion::Start()
{
    const auto unavailable = Availability();
    if (!unavailable.isEmpty())
        return unavailable;
    Stop();
    const auto id = QUuid::createUuid().toString(QUuid::Id128);
    const auto event = "Local\\AirPodsDesktop.Stop." + id;
    _close = CreateEventW(nullptr, TRUE, FALSE, event.toStdWString().c_str());
    if (!_close)
        return "No se pudo preparar el cierre del complemento.";
    _runtime = QCoreApplication::applicationDirPath() + "/client-" + id;
    const auto dir = Installed();
    if (dir.isEmpty() || !Copy(dir, _runtime) || !QFile::copy(Bridge(), _runtime + "/WPods.dll"))
        return "No se pudo preparar la copia temporal del cliente.";
    auto environment = QProcessEnvironment::systemEnvironment();
    environment.insert("APD_PANEL_PID", QString::number(QCoreApplication::applicationPid()));
    environment.insert("APD_PANEL_CLOSE", event);
    _client.setProcessEnvironment(environment);
    _client.setWorkingDirectory(_runtime);
    _client.start(_runtime + "/WPods.exe", {"--startup"});
    if (!_client.waitForStarted(4000))
        return "No se pudo iniciar el complemento de WPods.";
    return {};
}

void Companion::Stop()
{
    if (_close) {
        SetEvent(_close);
        if (_client.state() != QProcess::NotRunning)
            _client.waitForFinished(10000);
        CloseHandle(_close);
        _close = nullptr;
    }
}

} // namespace Portable
