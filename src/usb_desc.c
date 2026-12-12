/*
 * STC-Link —— USB 描述符（设备 / 配置 / 字符串 / BOS / MS OS 2.0）
 *
 * 对外身份（对主机调试工具的兼容性契约，改之前先读）：
 *   设备    0D28:0204（DAP v2 bulk 设备的通用 VID:PID）
 *   bcdUSB  0x0210（BOS + MS OS 2.0 的前提：Windows 只在 >= 2.01 时才要 BOS）
 *   产品串  "CMSIS-DAP"（调试器按 "CMSIS-DAP" 子串识别探针；pyocd list 显示
 *           "STC-Link CMSIS-DAP" = vendor + product）
 *   接口 0  vendor FF/00/00，iInterface = "STC-Link CMSIS-DAP v2"
 *   WinUSB  MS OS 2.0（BOS 33B + 170B 描述符集合），vendor code = 0x20，
 *           DeviceInterfaceGUID = {CDB3B5AD-293B-4663-AA36-1AAE46463776}
 *
 * 正式镜像（stc-link，DAP+CDC）：复合设备，bDeviceClass = EF/02/01 + IAD，
 * 98B 配置 / 3 接口 / 5 端点（接口 0 DAP -> IAD -> 接口 1 CDC 控制 + 4 个功能
 * 描述符 + EP3 IN -> 接口 2 CDC 数据 + EP4 OUT / EP5 IN）。
 * 精简镜像（stc-link-lite，仅 DAP）：49B 配置 / 2 接口 + 1 个 IAD，
 * 见下面 DAP_VARIANT_CDC=0 分支。
 *
 * 描述符用**手写字节数组**而不是任何框架的 *_DESCRIPTOR_INIT 宏：
 *   1. 手写字节与偏移一一对应，便于直接核对产物 hex；
 *   2. MS OS 2.0 的 170 字节集合本来就必须手写（长度字段/UTF-16 属性名）；
 *   3. 长度字段的编译期自检见文件末尾。
 * 描述符是 const，全部放 code 空间，不占 XRAM。
 *
 * 与设备栈的接口（usbdev/stc_usb_dev.h 的应用契约）：
 *   usb_dev_device_desc / usb_dev_config_desc / usb_dev_bos_desc /
 *   usb_dev_msos2_desc、usb_dev_ep_cfg[]、
 *   usb_app_string()、usb_app_class_setup()（本文件末尾）、
 *   usb_app_extra_desc()（本文件末尾的桩：DAP 镜像没有 HID 等额外描述符）。
 */


#include <stddef.h> /* NULL */

#include "usb_desc.h"

#if DAP_VARIANT_CDC
#include "cdc_bridge.h"
#endif

/*==========================================================================
 * 1. 设备描述符（18B）
 *
 * bNumConfigurations = 1；iMan/iProd/iSerial = 1/2/3。
 * bcdDevice = 0x0100（与 DAP_FW_VER 无关；改固件不必动它）。
 *========================================================================*/

#if DAP_VARIANT_CDC
/* 复合设备：class/subclass/protocol = EF/02/01（IAD 复合设备），
 * Windows 于是加载 usbccgp.sys，按功能分别绑定 WinUSB / usbser.sys。 */
const uint8_t usb_dev_device_desc[18] = {
    0x12, 0x01,             /* bLength=18, DEVICE */
    0x10, 0x02,             /* bcdUSB = 0x0210 */
    0xEF, 0x02, 0x01,       /* class/subclass/protocol = EF/02/01 */
    0x40,                   /* bMaxPacketSize0 = 64 */
    0x28, 0x0D,             /* idVendor  = 0x0D28 */
    0x04, 0x02,             /* idProduct = 0x0204 */
    0x00, 0x01,             /* bcdDevice = 1.00 */
    0x01, 0x02, 0x03,       /* iManufacturer / iProduct / iSerial */
    0x01                    /* bNumConfigurations = 1 */
};
#else
/* 非 CDC 变体（lite 镜像 stc-link-lite）：DAP-only 也必须呈现为"组合设备"
 * （EF/02/01 + IAD + 第二个空接口），否则 Windows 不会把 MS OS 2.0
 * CompatibleID=WINUSB 套到接口子节点上 —— 表现为"设备能枚举，但代码 28：
 * 没有兼容驱动程序"。 */
const uint8_t usb_dev_device_desc[18] = {
    0x12, 0x01,             /* bLength=18, DEVICE */
    0x10, 0x02,             /* bcdUSB = 0x0210（BOS + MS OS 2.0 路径） */
    0xEF, 0x02, 0x01,       /* class/subclass/protocol = EF/02/01（组合设备） */
    0x40,                   /* bMaxPacketSize0 = 64 */
    0x28, 0x0D,             /* idVendor  = 0x0D28 */
    0x04, 0x02,             /* idProduct = 0x0204 */
    0x00, 0x01,             /* bcdDevice = 1.00 */
    0x01, 0x02, 0x03,       /* iManufacturer / iProduct / iSerial */
    0x01                    /* bNumConfigurations = 1 */
};
#endif

/*==========================================================================
 * 2. 配置描述符
 *========================================================================*/

#if DAP_VARIANT_CDC

/* 98 字节，3 接口，5 端点：
 * 偏移  长度  内容
 *   0    9   配置（wTotalLength = 98）
 *   9    9   接口 0：DAP vendor FF/00/00，2 端点，iInterface = 4
 *  18    7   EP1 OUT bulk 64
 *  25    7   EP2 IN  bulk 64
 *  32    8   IAD（bFirstInterface=1，2 个接口，class 02/02/01）
 *  40    9   接口 1：CDC 通信控制（02/02/01），1 端点，iInterface = 5
 *  49    5   CDC Header（bcdCDC 1.10）
 *  54    5   CDC Call Management（bmCapabilities=0，bDataInterface=2）
 *  59    4   CDC ACM（bmCapabilities=0x02）
 *  63    5   CDC Union（master=1，slave=2）
 *  68    7   EP3 IN interrupt 16B，bInterval=1
 *  75    9   接口 2：CDC 数据（0A/00/00），2 端点，无接口串
 *  84    7   EP4 OUT bulk 64
 *  91    7   EP5 IN  bulk 64
 *                                                    合计 98 = 0x62
 */
const uint8_t usb_dev_config_desc[] = {
    /* ---- 配置描述符 ---- */
    0x09, 0x02,
    0x62, 0x00,             /* wTotalLength = 98 */
    0x03,                   /* bNumInterfaces = 3 */
    0x01,                   /* bConfigurationValue = 1 */
    0x00,                   /* iConfiguration = 0 */
    0x80,                   /* bmAttributes：总线供电，不支持远程唤醒 */
    0x32,                   /* bMaxPower = 100 mA */

    /* ---- 接口 0：CMSIS-DAP v2 vendor bulk ---- */
    0x09, 0x04,
    0x00,                   /* bInterfaceNumber = 0 */
    0x00,                   /* bAlternateSetting */
    0x02,                   /* bNumEndpoints = 2 */
    0xFF, 0x00, 0x00,       /* class/subclass/protocol = FF/00/00（vendor） */
    0x04,                   /* iInterface = 4（"STC-Link CMSIS-DAP v2"） */
    0x07, 0x05, 0x01, 0x02, 0x40, 0x00, 0x00,   /* EP1 OUT bulk，64B */
    0x07, 0x05, 0x82, 0x02, 0x40, 0x00, 0x00,   /* EP2 IN  bulk，64B */

    /* ---- IAD：接口 1/2 组成一个 CDC ACM 功能 ---- */
    0x08, 0x0B,
    0x01,                   /* bFirstInterface = 1 */
    0x02,                   /* bInterfaceCount = 2 */
    0x02, 0x02, 0x01,       /* class/subclass/protocol = 02/02/01 */
    0x05,                   /* iFunction = 5（"STC-Link CDC"） */

    /* ---- 接口 1：CDC 通信控制接口 ---- */
    0x09, 0x04,
    0x01,                   /* bInterfaceNumber = 1 */
    0x00,
    0x01,                   /* bNumEndpoints = 1（只有通知端点） */
    0x02, 0x02, 0x01,
    0x05,                   /* iInterface = 5 */
    /* CDC Header */
    0x05, 0x24, 0x00, 0x10, 0x01,
    /* CDC Call Management：不做呼叫管理，数据接口 = 2 */
    0x05, 0x24, 0x01, 0x00, 0x02,
    /* CDC ACM：支持 Set/Get_Line_Coding 与 Set_Control_Line_State */
    0x04, 0x24, 0x02, 0x02,
    /* CDC Union：主接口 1（控制），从接口 2（数据） */
    0x05, 0x24, 0x06, 0x01, 0x02,
    /* EP3 IN：interrupt，16B（SERIAL_STATE 通知只要 10B，留余量），1ms */
    0x07, 0x05, 0x83, 0x03, 0x10, 0x00, 0x01,

    /* ---- 接口 2：CDC 数据接口 ---- */
    0x09, 0x04,
    0x02,                   /* bInterfaceNumber = 2 */
    0x00,
    0x02,                   /* bNumEndpoints = 2 */
    0x0A, 0x00, 0x00,       /* class/subclass/protocol = 0A/00/00（data） */
    0x00,                   /* iInterface = 0 */
    0x07, 0x05, 0x04, 0x02, 0x40, 0x00, 0x00,   /* EP4 OUT bulk，64B */
    0x07, 0x05, 0x85, 0x02, 0x40, 0x00, 0x00    /* EP5 IN  bulk，64B */
};

#else /* 非 CDC 变体（lite 镜像）：DAP-only 组合设备（2 接口 + 1 个 IAD） */

/* 49 字节，2 接口，2 端点。布局：
 *   0    9   配置（wTotalLength = 49，bNumInterfaces = 2）
 *   9    8   IAD（bFirstInterface=0，bInterfaceCount=2，class FF/00/00）
 *  17    9   接口 0：DAP vendor FF/00/00，2 端点，iInterface = 4
 *  26    7   EP1 OUT bulk 64
 *  33    7   EP2 IN  bulk 64
 *  40    9   接口 1：占位 vendor 接口（0 端点）——只为把设备凑成"组合设备"
 *
 * 为什么需要这个空接口：Windows 只在组合设备上把 MS OS 2.0 兼容 ID 套到
 * 接口子节点；单接口设备没有"功能子节点"，CompatibleID=WINUSB 无处可套，
 * 结果就是"设备能枚举，但代码 28：没有兼容驱动"。IAD 把 0/1 接口绑成一个
 * 功能，usbccgp 只建一个子节点，驱动仍只绑一次；pyOCD/OpenOCD 按
 * "vendor class + 2 个 bulk 端点"筛选会跳过 0 端点的接口 1。 */
const uint8_t usb_dev_config_desc[] = {
    /* ---- 配置描述符 ---- */
    0x09, 0x02,
    0x31, 0x00,             /* wTotalLength = 49 */
    0x02,                   /* bNumInterfaces = 2 */
    0x01,                   /* bConfigurationValue = 1 */
    0x00,                   /* iConfiguration = 0 */
    0x80,                   /* bmAttributes：总线供电 */
    0x32,                   /* bMaxPower = 100 mA */

    /* ---- IAD：接口 0/1 组成一个 vendor 功能 ---- */
    0x08, 0x0B,
    0x00,                   /* bFirstInterface = 0 */
    0x02,                   /* bInterfaceCount = 2 */
    0xFF, 0x00, 0x00,       /* class/subclass/protocol = FF/00/00 */
    0x00,                   /* iFunction = 0 */

    /* ---- 接口 0：CMSIS-DAP v2 vendor bulk ---- */
    0x09, 0x04,
    0x00,                   /* bInterfaceNumber = 0 */
    0x00,                   /* bAlternateSetting */
    0x02,                   /* bNumEndpoints = 2 */
    0xFF, 0x00, 0x00,       /* class/subclass/protocol = FF/00/00（vendor） */
    0x04,                   /* iInterface = 4（"STC-Link CMSIS-DAP v2"） */
    0x07, 0x05, 0x01, 0x02, 0x40, 0x00, 0x00,   /* EP1 OUT bulk，64B */
    0x07, 0x05, 0x82, 0x02, 0x40, 0x00, 0x00,   /* EP2 IN  bulk，64B */

    /* ---- 接口 1：占位（0 端点，不参与数据传输） ---- */
    0x09, 0x04,
    0x01,                   /* bInterfaceNumber = 1 */
    0x00,                   /* bAlternateSetting */
    0x00,                   /* bNumEndpoints = 0 */
    0xFF, 0x00, 0x00,       /* class/subclass/protocol = FF/00/00 */
    0x00                    /* iInterface = 0 */
};

#endif /* DAP_VARIANT_CDC */

/*==========================================================================
 * 3. BOS + MS OS 2.0（WinUSB 免驱绑定的关键；MS OS 1.0 回退目标不编译这一大段）
 *
 * 交互流程（Windows 8.1/10/11）：
 *   1) GET_DESCRIPTOR(BOS)            -> bos_desc（33B）
 *      里面的 platform capability 告诉 Windows：本设备支持 MS OS 2.0，
 *      描述符集合总长 170，vendor code = 0x20；
 *   2) 自定义请求 bRequest=0x20 wIndex=7 (GET_DESCRIPTOR_SET)
 *                                     -> msos2_desc（170B）
 *      子集覆盖接口 0，写 CompatibleID="WINUSB"，并给出
 *      DeviceInterfaceGUIDs = {CDB3B5AD-...}（libusb/pyOCD 打开设备用）。
 *
 * 长度必须逐字节对：wTotalLength=33，wMSOSDescriptorSetTotalLength=170，
 * 每个子描述符的 wLength 见下面注释；写错会让 Windows 反复重试并报代码 10/28。
 *========================================================================*/

#define USBD_WINUSB_VENDOR_CODE 0x20u

/* ---- BOS：5B 头 + 1 个 28B MS OS 2.0 platform capability = 33B ---- */
#define BOS_DESC_LEN 33u

const uint8_t usb_dev_bos_desc[BOS_DESC_LEN] = {
    0x05, 0x0F,             /* BOS 头：bLength=5, type=0x0F */
    0x21, 0x00,             /* wTotalLength = 33 */
    0x01,                   /* bNumDeviceCaps = 1 */
    /* ---- Platform capability（MS OS 2.0）---- */
    0x1C,                   /* bLength = 28 */
    0x10,                   /* bDescriptorType = DEVICE_CAPABILITY */
    0x05,                   /* bDevCapabilityType = PLATFORM */
    0x00,                   /* bReserved */
    /* PlatformCapabilityUUID = {D8DD60DF-4589-4CC7-9CD2-659D9E648A9F} */
    0xDF, 0x60, 0xDD, 0xD8, 0x89, 0x45, 0xC7, 0x4C,
    0x9C, 0xD2, 0x65, 0x9D, 0x9E, 0x64, 0x8A, 0x9F,
    0x00, 0x00, 0x03, 0x06, /* dwWindowsVersion = 0x06030000（Win8.1+） */
    0xAA, 0x00,             /* wMSOSDescriptorSetTotalLength = 170 */
    USBD_WINUSB_VENDOR_CODE,/* bVendorCode = 0x20 */
    0x00                    /* bAltEnumCode = 0 */
};

/* ---- MS OS 2.0 描述符集合：10B 头 + 160B 子集 = 170B ---- */
#define MSOS2_DESC_LEN 170u

const uint8_t usb_dev_msos2_desc[MSOS2_DESC_LEN] = {
    /* ---- Set Header（10B）---- */
    0x0A, 0x00,             /* wLength = 10 */
    0x00, 0x00,             /* wDescriptorType = SET_HEADER */
    0x00, 0x00, 0x03, 0x06, /* dwWindowsVersion = 0x06030000 */
    0xAA, 0x00,             /* wDescriptorSetTotalLength = 170 */

    /* ---- Function Subset Header（8B）：只覆盖接口 0（DAP）----
     * 【上机修复 2026-12-12】wDescriptorType 必须是 MS_OS_20_SUBSET_HEADER_FUNCTION
     * = 0x0002（Microsoft OS 2.0 Descriptors Specification §Table 9/12）。
     * 这里原先手写成了 0x0008（误把 SUBSCRIPTION 的“8 字节长度”当成了类型值），
     * Windows 解析描述符集时遇到未知类型 8 → 报
     * “USB 设备返回的 Microsoft 操作系统 2.0 描述符集无效”。 */
    0x08, 0x00,             /* wLength = 8 */
    0x02, 0x00,             /* wDescriptorType = SUBSET_HEADER_FUNCTION (0x02) */
    0x00,                   /* bFirstInterface = 0 */
    0x00,                   /* bReserved */
    0xA0, 0x00,             /* wSubsetLength = 160 */

    /* ---- Compatible ID（20B）："WINUSB" ---- */
    0x14, 0x00,             /* wLength = 20 */
    0x03, 0x00,             /* wDescriptorType = FEATURE_COMPATIBLE_ID */
    'W', 'I', 'N', 'U', 'S', 'B', 0x00, 0x00,
    0x00, 0x00, 0x00, 0x00, 0x00, 0x00, 0x00, 0x00,

    /* ---- Registry Property（132B）：DeviceInterfaceGUIDs（REG_MULTI_SZ）----
     * 这个 GUID 是 DAP v2 bulk 设备通用的 DeviceInterfaceGUID，
     * 主机端调试工具的 WinUSB 打开逻辑都按它匹配。 */
    0x84, 0x00,             /* wLength = 132 */
    0x04, 0x00,             /* wDescriptorType = FEATURE_REG_PROPERTY */
    0x07, 0x00,             /* wPropertyDataType = REG_MULTI_SZ */
    0x2A, 0x00,             /* wPropertyNameLength = 42（含结尾 0） */
    'D', 0, 'e', 0, 'v', 0, 'i', 0, 'c', 0, 'e', 0,
    'I', 0, 'n', 0, 't', 0, 'e', 0, 'r', 0, 'f', 0, 'a', 0, 'c', 0, 'e', 0,
    'G', 0, 'U', 0, 'I', 0, 'D', 0, 's', 0, 0, 0,
    0x50, 0x00,             /* wPropertyDataLength = 80（含双结尾 0） */
    '{', 0,
    'C', 0, 'D', 0, 'B', 0, '3', 0, 'B', 0, '5', 0, 'A', 0, 'D', 0,
    '-', 0,
    '2', 0, '9', 0, '3', 0, 'B', 0,
    '-', 0,
    '4', 0, '6', 0, '6', 0, '3', 0,
    '-', 0,
    'A', 0, 'A', 0, '3', 0, '6', 0,
    '-', 0,
    '1', 0, 'A', 0, 'A', 0, 'E', 0, '4', 0, '6', 0, '4', 0, '6', 0,
    '3', 0, '7', 0, '7', 0, '6', 0,
    '}', 0, 0, 0, 0, 0
};


/*==========================================================================
 * 4. 字符串描述符
 *
 * 设备栈的 usb_app_string(index) 返回**普通 C 字符串**（ASCII），栈自己
 * 逐字节转成 UTF-16LE 并填 bLength。index 0（LANGID）由栈内置作答。
 *
 * 字符串内容与 usb_ident.h 里的 USB_STR_* 共用：USB 描述符与 DAP_Info
 * （完整镜像经 DAP_config.h 的 DAP_STR_* 别名，lite 镜像经 main_lite.c 内置命令层）
 * 返回的制造商/产品/序列号永远一致。
 *========================================================================*/

const char *usb_app_string(uint8_t index)
{
    switch (index) {
        case STR_IDX_MANUFACTURER: return USB_STR_VENDOR;
        case STR_IDX_PRODUCT:      return USB_STR_PRODUCT;
        case STR_IDX_SERIAL:
            /* 芯片唯一 ID 派生的序列号（见 board.c）：纯 14 位十六进制，
             * 多台探针天然唯一。 */
            return board_serial();
        case STR_IDX_DAP_ITF:      return USB_STR_DAP_ITF;
#if DAP_VARIANT_CDC
        case STR_IDX_CDC_ITF:      return USB_STR_CDC_ITF;
#endif
        default:                   return NULL;
    }
}

/*==========================================================================
 * 5. 额外描述符钩子（设备栈的 usb_app_extra_desc 契约）
 *
 * 设备栈只在 EP0 GET_DESCRIPTOR 遇到它不认识的描述符类型时调用本函数
 * （HID 报告描述符 0x22 之类）。stc-link 两个镜像只有 DEVICE / CONFIG /
 * STRING / BOS，主机不会来要别的类型，所以这里给一个恒返回 NULL 的桩：
 * 设备栈据此对未知类型回 STALL（与加钩子之前的行为完全一致）。
 * 需要额外描述符（HID 等）的工程才提供真正的报告描述符。
 *
 * 【为什么套 #if】栈侧钩子由编译期开关 USB_DEV_EXTRA_DESC 控制（默认 0，
 * 见 usbdev/stc_usb_dev.h §0）。SDCC 的 sdld 不做函数级垃圾回收：
 * 哪怕这个桩没人引用也会被原样链接进镜像（实测 +56B），从而改变 .hex 并让
 * stc-link-lite 的 12 KiB 预算（原余量 84B）只剩 28B。DAP 镜像不需要额外
 * 描述符，所以默认不编译它；将来真要给 DAP 加 HID 等描述符时，在目标里
 * 定义 USB_DEV_EXTRA_DESC=1 并把本桩换成真实实现即可。
 *========================================================================*/

#if USB_DEV_EXTRA_DESC
const __code uint8_t *usb_app_extra_desc(uint8_t type, uint8_t index,
                                         uint16_t *len)
{
    (void)type;
    (void)index;
    *len = 0u;
    return 0;
}
#endif /* USB_DEV_EXTRA_DESC */

/*==========================================================================
 * 6. 数据端点表
 *
 * 设备栈（usbdev/）不解析配置描述符：SET_CONFIGURATION / 总线复位
 * 时只按这张表写方向、包长、数据翻转与 FIFO。表必须与配置描述符里的端点
 * 描述符一一对应（端点号 / 方向 / wMaxPacketSize），改动时两边一起改。
 *========================================================================*/

const usb_ep_cfg_t usb_dev_ep_cfg[] = {
    { DAP_OUT_EP, 64u },
    { DAP_IN_EP,  64u },
#if DAP_VARIANT_CDC
    { CDC_INT_EP, 16u },
    { CDC_OUT_EP, 64u },
    { CDC_IN_EP,  64u },
#endif
    { 0u, 0u } /* 结束标记 */
};

/*==========================================================================
 * 7. 类请求处理（设备栈的应用层契约；仅 CDC 复合镜像）
 *
 * 设备栈只处理标准请求和 Microsoft OS 自定义请求；类请求（bmRequestType
 * type = 0x20）交给应用。接口 1（CDC 通信控制）的请求转给 cdc_bridge.c；
 * 非 CDC 镜像没有类接口，一律 STALL。
 *========================================================================*/

#if DAP_VARIANT_CDC
int8_t usb_app_class_setup(const struct usb_setup_packet *setup,
                           const uint8_t *out_data, uint8_t out_len,
                           const uint8_t **in_data, uint16_t *in_len)
{
#if DAP_VARIANT_CDC
    return cdc_bridge_class_setup(setup, out_data, out_len, in_data, in_len);
#else
    (void)setup;
    (void)out_data;
    (void)out_len;
    (void)in_data;
    (void)in_len;
    return -1; /* 非 CDC 目标没有类接口：STALL */
#endif
}

#endif /* DAP_VARIANT_CDC */

/*==========================================================================
 * 8. 编译期自检：手写字节数组最容易出的错是"长度字段与数组长度不同步"
 *========================================================================*/

_Static_assert(sizeof(usb_dev_device_desc) == 18, "device_desc 必须是 18 字节");
_Static_assert(sizeof(usb_dev_config_desc) == USB_CONFIG_TOTAL_LEN,
               "config_desc 长度与 wTotalLength 不同步");
_Static_assert(sizeof(usb_dev_bos_desc) == BOS_DESC_LEN, "bos_desc 必须是 33 字节");
_Static_assert(sizeof(usb_dev_msos2_desc) == MSOS2_DESC_LEN, "msos2_desc 必须是 170 字节");

