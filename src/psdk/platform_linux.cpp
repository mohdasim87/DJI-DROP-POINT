// psdk/platform_linux.cpp — see header. Status: unverified — requires hardware.
#include "platform_linux.h"

#include <dji_logger.h>
#include <dji_platform.h>

#include <cstdio>
#include <stdexcept>
#include <string>

// DJI sample OSAL + USB-bulk HAL, compiled straight from the PSDK checkout
// (see src/psdk/CMakeLists.txt). These headers are C; the extern "C" blocks
// live inside them.
extern "C" {
#include "osal.h"
#include "osal_fs.h"
#include "osal_socket.h"
#include "hal_usb_bulk.h"
}

// The Raspberry Pi variant of the same HAL (identical .c, different header
// constants — its VID/PID is 0x2CA3/0xF001 and it opens /dev/usb-ffs/
// bulk{1,2,3}/ep{1,2}, matching the gadget our droppoint-usb-gadget script
// creates on a generic computer). Compiled with renamed symbols
// (src/psdk/CMakeLists.txt); the Manifold 3 set keeps its own gadget's
// names above. Picked per psdk_platform at registration time.
extern "C" {
T_DjiReturnCode RaspiHalUsbBulk_Init(T_DjiHalUsbBulkInfo usbBulkInfo,
                                     T_DjiUsbBulkHandle* usbBulkHandle);
T_DjiReturnCode RaspiHalUsbBulk_DeInit(T_DjiUsbBulkHandle usbBulkHandle);
T_DjiReturnCode RaspiHalUsbBulk_WriteData(T_DjiUsbBulkHandle usbBulkHandle,
                                          const uint8_t* buf, uint32_t len,
                                          uint32_t* realLen);
T_DjiReturnCode RaspiHalUsbBulk_ReadData(T_DjiUsbBulkHandle usbBulkHandle,
                                         uint8_t* buf, uint32_t len,
                                         uint32_t* realLen);
T_DjiReturnCode RaspiHalUsbBulk_GetDeviceInfo(T_DjiHalUsbBulkDeviceInfo* deviceInfo);
}

#include "hal_i2c.h"
#include "hal_uart.h"

namespace droppoint::psdk {

// Defined in hal_uart.cpp / hal_i2c.cpp (the anonymous namespaces there keep
// the C callbacks private).
void FillUartHandler(T_DjiHalUartHandler* handler);
void FillI2cHandler(T_DjiHalI2cHandler* handler);

namespace {

void Check(T_DjiReturnCode code, const char* what) {
    if (code != DJI_ERROR_SYSTEM_MODULE_CODE_SUCCESS) {
        throw std::runtime_error(std::string("PSDK platform init: ") + what +
                                 " failed (0x" + std::to_string(static_cast<unsigned long long>(code)) +
                                 ")");
    }
}

T_DjiReturnCode PrintConsole(const uint8_t* data, uint16_t dataLen) {
    std::fwrite(data, 1, dataLen, stdout);
    std::fflush(stdout);
    return DJI_ERROR_SYSTEM_MODULE_CODE_SUCCESS;
}

}  // namespace

void RegisterPlatformHandlers(const util::config::AircraftConfig& aircraft) {
    // OSAL — everything from the DJI sample's common osal files.
    T_DjiOsalHandler osal{};
    osal.TaskCreate = Osal_TaskCreate;
    osal.TaskDestroy = Osal_TaskDestroy;
    osal.TaskSleepMs = Osal_TaskSleepMs;
    osal.MutexCreate = Osal_MutexCreate;
    osal.MutexDestroy = Osal_MutexDestroy;
    osal.MutexLock = Osal_MutexLock;
    osal.MutexUnlock = Osal_MutexUnlock;
    osal.SemaphoreCreate = Osal_SemaphoreCreate;
    osal.SemaphoreDestroy = Osal_SemaphoreDestroy;
    osal.SemaphoreWait = Osal_SemaphoreWait;
    osal.SemaphoreTimedWait = Osal_SemaphoreTimedWait;
    osal.SemaphorePost = Osal_SemaphorePost;
    osal.Malloc = Osal_Malloc;
    osal.Free = Osal_Free;
    osal.GetTimeMs = Osal_GetTimeMs;
    osal.GetTimeUs = Osal_GetTimeUs;
    osal.GetRandomNum = Osal_GetRandomNum;
    Check(DjiPlatform_RegOsalHandler(&osal), "DjiPlatform_RegOsalHandler");

    T_DjiFileSystemHandler fs{};
    fs.FileOpen = Osal_FileOpen;
    fs.FileClose = Osal_FileClose;
    fs.FileWrite = Osal_FileWrite;
    fs.FileRead = Osal_FileRead;
    fs.FileSync = Osal_FileSync;
    fs.FileSeek = Osal_FileSeek;
    fs.DirOpen = Osal_DirOpen;
    fs.DirClose = Osal_DirClose;
    fs.DirRead = Osal_DirRead;
    fs.Mkdir = Osal_Mkdir;
    fs.Unlink = Osal_Unlink;
    fs.Rename = Osal_Rename;
    fs.Stat = Osal_Stat;
    Check(DjiPlatform_RegFileSystemHandler(&fs), "DjiPlatform_RegFileSystemHandler");

    T_DjiSocketHandler sock{};
    sock.Socket = Osal_Socket;
    sock.Bind = Osal_Bind;
    sock.Close = Osal_Close;
    sock.UdpSendData = Osal_UdpSendData;
    sock.UdpRecvData = Osal_UdpRecvData;
    sock.TcpListen = Osal_TcpListen;
    sock.TcpAccept = Osal_TcpAccept;
    sock.TcpConnect = Osal_TcpConnect;
    sock.TcpSendData = Osal_TcpSendData;
    sock.TcpRecvData = Osal_TcpRecvData;
    Check(DjiPlatform_RegSocketHandler(&sock), "DjiPlatform_RegSocketHandler");

    // The SDK Certified Chip on the Matrice 4 series must be registered
    // before the transport handler and DjiCore_Init — the SDK authenticates
    // over this bus by itself during init (docs/SETUP-MANUAL.md 5.3).
    if (aircraft.auth_chip.enabled) {
        ConfigureI2cHal(aircraft.auth_chip.i2c_device,
                        aircraft.auth_chip.reset_gpio_chip,
                        aircraft.auth_chip.reset_gpio_line,
                        aircraft.auth_chip.reset_pulse_ms);
        T_DjiHalI2cHandler i2c{};
        FillI2cHandler(&i2c);
        Check(DjiPlatform_RegHalI2cHandler(&i2c),
              "DjiPlatform_RegHalI2cHandler");
    }

    // Transport: the links psdk_link_mode asks for. The USB-bulk HAL has
    // two compiled variants (see top of file): Manifold 3's own gadget, or
    // the Raspberry Pi layout our gadget script creates on a generic
    // computer.
    const auto register_uart = [&]() {
        ConfigureUartHal(aircraft.uart_device,
                         static_cast<std::uint16_t>(aircraft.uart_usb_vid),
                         static_cast<std::uint16_t>(aircraft.uart_usb_pid));
        T_DjiHalUartHandler uart{};
        FillUartHandler(&uart);
        Check(DjiPlatform_RegHalUartHandler(&uart), "DjiPlatform_RegHalUartHandler");
    };
    const auto register_bulk = [&]() {
        T_DjiHalUsbBulkHandler bulk{};
        if (aircraft.psdk_platform == util::config::PsdkPlatform::kManifold3) {
            bulk.UsbBulkInit = HalUsbBulk_Init;
            bulk.UsbBulkDeInit = HalUsbBulk_DeInit;
            bulk.UsbBulkWriteData = HalUsbBulk_WriteData;
            bulk.UsbBulkReadData = HalUsbBulk_ReadData;
            bulk.UsbBulkGetDeviceInfo = HalUsbBulk_GetDeviceInfo;
        } else {
            bulk.UsbBulkInit = RaspiHalUsbBulk_Init;
            bulk.UsbBulkDeInit = RaspiHalUsbBulk_DeInit;
            bulk.UsbBulkWriteData = RaspiHalUsbBulk_WriteData;
            bulk.UsbBulkReadData = RaspiHalUsbBulk_ReadData;
            bulk.UsbBulkGetDeviceInfo = RaspiHalUsbBulk_GetDeviceInfo;
        }
        Check(DjiPlatform_RegHalUsbBulkHandler(&bulk), "DjiPlatform_RegHalUsbBulkHandler");
    };
    switch (aircraft.psdk_link_mode) {
        case util::config::PsdkLinkMode::kOnlyUart:
            register_uart();
            break;
        case util::config::PsdkLinkMode::kUartAndUsbBulk:
            register_uart();
            register_bulk();
            break;
        case util::config::PsdkLinkMode::kOnlyUsbBulk:
            register_bulk();
            break;
        default:
            throw std::runtime_error(
                "PSDK platform init: aircraft.yaml psdk_link_mode is not supported by this "
                "build — 'only_uart', 'uart_and_usb_bulk' and 'only_usb_bulk' are "
                "implemented; the network modes are not");
    }

    T_DjiLoggerConsole printConsole{};
    printConsole.func = PrintConsole;
    printConsole.consoleLevel = DJI_LOGGER_CONSOLE_LOG_LEVEL_INFO;
    printConsole.isSupportColor = false;
    Check(DjiLogger_AddConsole(&printConsole), "DjiLogger_AddConsole");
}

}  // namespace droppoint::psdk
