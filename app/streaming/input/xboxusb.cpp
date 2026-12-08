#include "xboxusb.h"

#include <QAbstractNativeEventFilter>
#include <QCoreApplication>
#include <QRegularExpression>
#include <QSet>
#include <QStringList>
#include <SDL.h>
#include <windows.h>
#include <setupapi.h>
#include <algorithm>
#include <vector>

namespace {
// Device interface exported by the Windows XUSB driver.
constexpr GUID xusbInterface{0xec87f1e3, 0xc13b, 0x4100, {0xb5,0xf7,0x8b,0x84,0xd5,0x42,0x60,0xcb}};

QString pairId(unsigned vendor, unsigned product)
{
    return QStringLiteral("0x%1/0x%2").arg(vendor,4,16,QLatin1Char('0')).arg(product,4,16,QLatin1Char('0'));
}

QSet<QString> systemXboxIds()
{
    QSet<QString> ids;
    HDEVINFO devices = SetupDiGetClassDevsW(&xusbInterface, nullptr, nullptr, DIGCF_PRESENT | DIGCF_DEVICEINTERFACE);
    if (devices != INVALID_HANDLE_VALUE) {
        SP_DEVICE_INTERFACE_DATA iface{};
        iface.cbSize = sizeof(iface);
        static const QRegularExpression vidPid(QStringLiteral("vid_([0-9a-f]{4})&pid_([0-9a-f]{4})"), QRegularExpression::CaseInsensitiveOption);
        for (DWORD i = 0; SetupDiEnumDeviceInterfaces(devices, nullptr, &xusbInterface, i, &iface); ++i) {
            DWORD bytes = 0;
            SetupDiGetDeviceInterfaceDetailW(devices, &iface, nullptr, 0, &bytes, nullptr);
            if (bytes < sizeof(SP_DEVICE_INTERFACE_DETAIL_DATA_W)) continue;
            std::vector<BYTE> storage(bytes);
            auto* detail = reinterpret_cast<SP_DEVICE_INTERFACE_DETAIL_DATA_W*>(storage.data());
            detail->cbSize = sizeof(*detail);
            if (!SetupDiGetDeviceInterfaceDetailW(devices, &iface, detail, bytes, nullptr, nullptr)) continue;
            const auto match = vidPid.match(QString::fromWCharArray(detail->DevicePath));
            if (!match.hasMatch()) continue;
            const auto vendor = match.captured(1).toUInt(nullptr, 16);
            const auto product = match.captured(2).toUInt(nullptr, 16);
            if (vendor && product) ids.insert(pairId(vendor, product));
        }
        SetupDiDestroyDeviceInfoList(devices);
    }
    // XInput-compatible gamepads also expose an IG_ HID collection via Raw Input.
    UINT count = 0;
    if (GetRawInputDeviceList(nullptr, &count, sizeof(RAWINPUTDEVICELIST)) != 0 || !count) return ids;
    std::vector<RAWINPUTDEVICELIST> raw(count);
    UINT got = GetRawInputDeviceList(raw.data(), &count, sizeof(RAWINPUTDEVICELIST));
    if (got == UINT(-1)) return ids;
    for (UINT i = 0; i < got; ++i) {
        if (raw[i].dwType != RIM_TYPEHID) continue;
        RID_DEVICE_INFO info{};
        UINT size = info.cbSize = sizeof(info);
        if (GetRawInputDeviceInfoW(raw[i].hDevice, RIDI_DEVICEINFO, &info, &size) == UINT(-1) ||
            !info.hid.dwVendorId || !info.hid.dwProductId || info.hid.usUsagePage != 1 || (info.hid.usUsage != 4 && info.hid.usUsage != 5)) continue;
        UINT len = 0;
        GetRawInputDeviceInfoW(raw[i].hDevice, RIDI_DEVICENAME, nullptr, &len);
        if (!len) continue;
        std::vector<wchar_t> name(len+1);
        if (GetRawInputDeviceInfoW(raw[i].hDevice, RIDI_DEVICENAME, name.data(), &len) == UINT(-1)) continue;
        if (QString::fromWCharArray(name.data()).contains(QStringLiteral("&IG_"), Qt::CaseInsensitive))
            ids.insert(pairId(info.hid.dwVendorId, info.hid.dwProductId));
    }
    return ids;
}

struct Policy : QAbstractNativeEventFilter {
    QByteArray initialIgnore, appliedIgnore;
    bool initialized = false, enabled = true, claim = false, dirty = true;

    bool nativeEventFilter(const QByteArray&, void* message,
#if QT_VERSION >= QT_VERSION_CHECK(6, 0, 0)
                           qintptr*
#else
                           long*
#endif
                           ) override {
        if (static_cast<MSG*>(message)->message == WM_DEVICECHANGE) dirty = true;
        return false;
    }
};

Policy& policy() { static Policy p; return p; }
}

void XboxUsb::configure(bool enabled, bool claimRecognized)
{
    auto& p = policy();
    if (!p.initialized) {
        p.initialIgnore = SDL_GetHint(SDL_HINT_HIDAPI_IGNORE_DEVICES);
        p.appliedIgnore = p.initialIgnore;
        if (QCoreApplication::instance()) QCoreApplication::instance()->installNativeEventFilter(&p);
        p.initialized = true;
    }
    p.enabled = enabled;
    p.claim = claimRecognized;
    p.dirty = true;
    refresh();
    SDL_SetHint(SDL_HINT_JOYSTICK_HIDAPI_XBOX, enabled ? "1" : "0");
}

void XboxUsb::devicesChanged() { policy().dirty = true; }

void XboxUsb::refresh()
{
    auto& p = policy();
    if (!p.initialized || !p.dirty) return;
    p.dirty = false;
    QByteArray ignore = p.initialIgnore;
    if (p.enabled && !p.claim) {
        auto ids = systemXboxIds().values();
        std::sort(ids.begin(), ids.end());
        const auto existing = p.initialIgnore.toLower().split(',');
        for (const auto& id : ids) {
            if (existing.contains(id.toLatin1())) continue;
            if (!ignore.isEmpty() && !ignore.endsWith(',')) ignore += ',';
            ignore += id.toLatin1();
        }
    }
    if (ignore != p.appliedIgnore) {
        // Only HIDAPI consults this list; the OS-backed SDL drivers remain available.
        if (ignore == p.initialIgnore && p.initialIgnore.isNull())
            SDL_ResetHint(SDL_HINT_HIDAPI_IGNORE_DEVICES);
        else
            SDL_SetHintWithPriority(SDL_HINT_HIDAPI_IGNORE_DEVICES, ignore.constData(), SDL_HINT_OVERRIDE);
        p.appliedIgnore = ignore;
    }
}
