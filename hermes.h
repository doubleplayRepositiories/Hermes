#ifndef HERMES_H
#define HERMES_H

typedef unsigned char       uint8_t;
typedef unsigned short      uint16_t;
typedef unsigned int        uint32_t;
typedef unsigned long long  uint64_t;
typedef signed char         int8_t;
typedef signed short        int16_t;
typedef signed int          int32_t;
typedef signed long long    int64_t;

typedef uint64_t            size_t;
typedef uint64_t            uintptr_t;

typedef uint8_t             bool;
#define true  ((bool)1)
#define false ((bool)0)

#define NULL ((void *)0)

#define HERMES_STATIC_ASSERT(cond, msg) \
    typedef char static_assert_##msg[(cond) ? 1 : -1]

HERMES_STATIC_ASSERT(sizeof(uint8_t)  == 1, uint8_width);
HERMES_STATIC_ASSERT(sizeof(uint16_t) == 2, uint16_width);
HERMES_STATIC_ASSERT(sizeof(uint32_t) == 4, uint32_width);
HERMES_STATIC_ASSERT(sizeof(uint64_t) == 8, uint64_width);
HERMES_STATIC_ASSERT(sizeof(size_t)   == 8, size_t_width);
HERMES_STATIC_ASSERT(sizeof(uintptr_t)== 8, uintptr_width);

#define MULTIBOOT2_BOOTLOADER_MAGIC  0x36D76289U

#define MB2_TAG_TYPE_END             0U
#define MB2_TAG_TYPE_CMDLINE         1U
#define MB2_TAG_TYPE_BOOT_LOADER     2U
#define MB2_TAG_TYPE_MODULE          3U
#define MB2_TAG_TYPE_BASIC_MEMINFO   4U
#define MB2_TAG_TYPE_BOOTDEV         5U
#define MB2_TAG_TYPE_MMAP            6U
#define MB2_TAG_TYPE_FRAMEBUFFER     8U
#define MB2_TAG_TYPE_ELF_SECTIONS    9U
#define MB2_TAG_TYPE_APM             10U
#define MB2_TAG_TYPE_EFI32           11U
#define MB2_TAG_TYPE_EFI64           12U
#define MB2_TAG_TYPE_SMBIOS          13U
#define MB2_TAG_TYPE_ACPI_OLD        14U
#define MB2_TAG_TYPE_ACPI_NEW        15U
#define MB2_TAG_TYPE_NETWORK         16U
#define MB2_TAG_TYPE_EFI_MMAP        17U

struct mb2_tag {
    uint32_t type;
    uint32_t size;
} __attribute__((packed));

struct mb2_tag_framebuffer {
    uint32_t type;
    uint32_t size;
    uint64_t framebuffer_addr;
    uint32_t framebuffer_pitch;
    uint32_t framebuffer_width;
    uint32_t framebuffer_height;
    uint8_t  framebuffer_bpp;
    uint8_t  framebuffer_type;
    uint16_t reserved;
} __attribute__((packed));

struct mb2_mmap_entry {
    uint64_t base_addr;
    uint64_t length;
    uint32_t type;
    uint32_t reserved;
} __attribute__((packed));

struct mb2_tag_mmap {
    uint32_t type;
    uint32_t size;
    uint32_t entry_size;
    uint32_t entry_version;
} __attribute__((packed));

struct hermes_fb {
    uintptr_t physical_address;
    uint32_t  width;
    uint32_t  height;
    uint32_t  pitch;
    uint8_t   bpp;
};

struct driver_object {
    uint16_t vendor_id;
    uint16_t device_id;
    uintptr_t base_address;
    uint8_t  irq;
    int    (*init)(void);
};

struct ipc_message {
    uint32_t  sender_pid;
    uint32_t  target_pid;
    void     *data_ptr;
    size_t    data_size;
    uint64_t  sequence;
};

#define HERMES_IPC_QUEUE_DEPTH  256U
#define HERMES_DRIVER_REGISTRY_CAPACITY  64U

#define PAGE_SIZE           4096ULL
#define PAGE_ALIGN_MASK     (~(PAGE_SIZE - 1ULL))
#define PAGE_ALIGN_UP(x)    (((uintptr_t)(x) + PAGE_SIZE - 1ULL) & PAGE_ALIGN_MASK)
#define PAGE_ALIGN_DOWN(x)  ((uintptr_t)(x) & PAGE_ALIGN_MASK)

#define KERNEL_PHYS_BASE    0x100000ULL

#define HERMES_COLOR_BGRA(r, g, b) \
    (((uint32_t)(r) << 16) | ((uint32_t)(g) << 8) | ((uint32_t)(b)))

#define HERMES_COLOR_BLACK   0x00000000U
#define HERMES_COLOR_WHITE   0x00FFFFFFU
#define HERMES_COLOR_RED     0x00FF0000U
#define HERMES_COLOR_GREEN   0x0000FF00U
#define HERMES_COLOR_BLUE    0x000000FFU
#define HERMES_COLOR_CYAN    0x0000FFFFU
#define HERMES_COLOR_MAGENTA 0x00FF00FFU
#define HERMES_COLOR_YELLOW  0x00FFFF00U

#define HERMES_NORETURN     __attribute__((noreturn))
#define HERMES_PACKED       __attribute__((packed))
#define HERMES_ALIGNED(n)   __attribute__((aligned(n)))
#define HERMES_UNUSED       __attribute__((unused))
#define HERMES_NOINLINE     __attribute__((noinline))
#define HERMES_ALWAYS_INLINE __attribute__((always_inline)) static inline

void hermes_main(uint32_t mb2_magic, uint64_t mb2_info_phys) HERMES_NORETURN;

bool hermes_parse_multiboot2(uint64_t mb2_info_phys, struct hermes_fb *fb);

void hermes_draw_pixel(uint32_t x, uint32_t y, uint32_t color);

void hermes_clear_screen(uint32_t color);

void hermes_draw_rect(uint32_t x, uint32_t y,
                      uint32_t w, uint32_t h,
                      uint32_t color);

int sys_register_driver(struct driver_object *drv);

struct driver_object *sys_lookup_driver(uint16_t vendor_id, uint16_t device_id);

int sys_unregister_driver(uint16_t vendor_id, uint16_t device_id);

uint32_t sys_driver_count(void);

int hermes_ipc_send(uint32_t target_pid, void *msg_ptr, size_t size);

int hermes_ipc_recv(uint32_t pid, void *out_buf, size_t *out_size);

#define HERMES_IPC_MAX_MSG_SIZE (65536U)

HERMES_ALWAYS_INLINE void
hermes_memset32(void *dst, uint32_t val, size_t count)
{
    uint32_t *p = (uint32_t *)dst;
    size_t i;
    for (i = 0; i < count; i++) {
        p[i] = val;
    }
}

HERMES_ALWAYS_INLINE void *
hermes_memset(void *dst, uint8_t val, size_t n)
{
    uint8_t *p = (uint8_t *)dst;
    size_t i;
    for (i = 0; i < n; i++) {
        p[i] = val;
    }
    return dst;
}

HERMES_ALWAYS_INLINE void *
hermes_memcpy(void *dst, const void *src, size_t n)
{
    uint8_t       *d = (uint8_t *)dst;
    const uint8_t *s = (const uint8_t *)src;
    size_t i;
    for (i = 0; i < n; i++) {
        d[i] = s[i];
    }
    return dst;
}

HERMES_ALWAYS_INLINE void
outb(uint16_t port, uint8_t val)
{
    __asm__ volatile ("outb %0, %1" : : "a"(val), "Nd"(port) : "memory");
}

HERMES_ALWAYS_INLINE uint8_t
inb(uint16_t port)
{
    uint8_t val;
    __asm__ volatile ("inb %1, %0" : "=a"(val) : "Nd"(port) : "memory");
    return val;
}

HERMES_ALWAYS_INLINE void
outw(uint16_t port, uint16_t val)
{
    __asm__ volatile ("outw %0, %1" : : "a"(val), "Nd"(port) : "memory");
}

HERMES_ALWAYS_INLINE uint16_t
inw(uint16_t port)
{
    uint16_t val;
    __asm__ volatile ("inw %1, %0" : "=a"(val) : "Nd"(port) : "memory");
    return val;
}

HERMES_ALWAYS_INLINE void
outl(uint16_t port, uint32_t val)
{
    __asm__ volatile ("outl %0, %1" : : "a"(val), "Nd"(port) : "memory");
}

HERMES_ALWAYS_INLINE uint32_t
inl(uint16_t port)
{
    uint32_t val;
    __asm__ volatile ("inl %1, %0" : "=a"(val) : "Nd"(port) : "memory");
    return val;
}

HERMES_ALWAYS_INLINE void
hermes_mfence(void)
{
    __asm__ volatile ("mfence" : : : "memory");
}

HERMES_ALWAYS_INLINE void HERMES_NORETURN
hermes_halt_forever(void)
{
    for (;;) {
        __asm__ volatile ("cli; hlt");
    }
    __builtin_unreachable();
}

#endif
