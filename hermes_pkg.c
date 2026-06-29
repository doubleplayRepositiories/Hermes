#include "hermes.h"

static struct driver_object  g_driver_registry[HERMES_DRIVER_REGISTRY_CAPACITY];
static uint8_t               g_driver_occupied[HERMES_DRIVER_REGISTRY_CAPACITY];
static uint32_t              g_driver_count;

static void
hermes_pkg_init_registry(void)
{
    hermes_memset(g_driver_registry, 0,
                  sizeof(struct driver_object) * HERMES_DRIVER_REGISTRY_CAPACITY);
    hermes_memset(g_driver_occupied, 0,
                  sizeof(uint8_t) * HERMES_DRIVER_REGISTRY_CAPACITY);
    g_driver_count = 0U;
}

int
sys_register_driver(struct driver_object *drv)
{
    uint32_t slot;
    uint32_t i;
    int      init_result;

    static uint8_t registry_initialised = 0U;

    if (registry_initialised == 0U) {
        hermes_pkg_init_registry();
        registry_initialised = 1U;
    }

    if (drv == NULL) {
        return -2;
    }

    slot = HERMES_DRIVER_REGISTRY_CAPACITY;
    for (i = 0U; i < HERMES_DRIVER_REGISTRY_CAPACITY; i++) {
        if (g_driver_occupied[i] == 0U) {
            slot = i;
            break;
        }
    }

    if (slot == HERMES_DRIVER_REGISTRY_CAPACITY) {
        return -1;
    }

    for (i = 0U; i < HERMES_DRIVER_REGISTRY_CAPACITY; i++) {
        if (g_driver_occupied[i] != 0U &&
            g_driver_registry[i].vendor_id == drv->vendor_id &&
            g_driver_registry[i].device_id == drv->device_id) {
            return 0;
        }
    }

    hermes_memcpy(&g_driver_registry[slot], drv, sizeof(struct driver_object));
    g_driver_occupied[slot] = 1U;
    g_driver_count++;

    if (drv->init != NULL) {
        init_result = drv->init();
        if (init_result != 0) {
            hermes_memset(&g_driver_registry[slot], 0, sizeof(struct driver_object));
            g_driver_occupied[slot] = 0U;
            g_driver_count--;
            return -3;
        }
    }

    return 0;
}

struct driver_object *
sys_lookup_driver(uint16_t vendor_id, uint16_t device_id)
{
    uint32_t i;

    for (i = 0U; i < HERMES_DRIVER_REGISTRY_CAPACITY; i++) {
        if (g_driver_occupied[i] != 0U &&
            g_driver_registry[i].vendor_id == vendor_id &&
            g_driver_registry[i].device_id == device_id) {
            return &g_driver_registry[i];
        }
    }

    return NULL;
}

int
sys_unregister_driver(uint16_t vendor_id, uint16_t device_id)
{
    uint32_t i;

    for (i = 0U; i < HERMES_DRIVER_REGISTRY_CAPACITY; i++) {
        if (g_driver_occupied[i] != 0U &&
            g_driver_registry[i].vendor_id == vendor_id &&
            g_driver_registry[i].device_id == device_id) {
            hermes_memset(&g_driver_registry[i], 0, sizeof(struct driver_object));
            g_driver_occupied[i] = 0U;
            g_driver_count--;
            return 0;
        }
    }

    return -1;
}

uint32_t
sys_driver_count(void)
{
    return g_driver_count;
}

#define HERMES_IPC_POOL_SIZE   (4U * 1024U * 1024U)
#define HERMES_IPC_QUEUE_MASK  (HERMES_IPC_QUEUE_DEPTH - 1U)

HERMES_STATIC_ASSERT(
    (HERMES_IPC_QUEUE_DEPTH & (HERMES_IPC_QUEUE_DEPTH - 1U)) == 0U,
    ipc_queue_depth_must_be_power_of_two);

struct ipc_entry {
    uint32_t  sender_pid;
    uint32_t  target_pid;
    size_t    payload_offset;
    size_t    payload_size;
    uint64_t  sequence;
};

static struct ipc_entry g_ipc_ring[HERMES_IPC_QUEUE_DEPTH];

static uint8_t g_ipc_payload_pool[HERMES_IPC_POOL_SIZE];

static uint64_t g_ipc_head;
static uint64_t g_ipc_tail;

static size_t   g_ipc_pool_write_offset;

static uint64_t g_ipc_sequence;

static uint8_t  g_ipc_initialised;

static void
hermes_ipc_init(void)
{
    hermes_memset(g_ipc_ring, 0, sizeof(g_ipc_ring));
    hermes_memset(g_ipc_payload_pool, 0, HERMES_IPC_POOL_SIZE);
    g_ipc_head              = 0ULL;
    g_ipc_tail              = 0ULL;
    g_ipc_pool_write_offset = 0U;
    g_ipc_sequence          = 1ULL;
    g_ipc_initialised       = 1U;
}

int
hermes_ipc_send(uint32_t target_pid, void *msg_ptr, size_t size)
{
    uint64_t      head_idx;
    uint64_t      tail_idx;
    uint64_t      used_slots;
    size_t        pool_offset;
    size_t        pool_end;
    struct ipc_entry *entry;

    if (g_ipc_initialised == 0U) {
        hermes_ipc_init();
    }

    if (msg_ptr == NULL || size == 0U) {
        return -2;
    }

    if (size > (size_t)HERMES_IPC_MAX_MSG_SIZE) {
        return -3;
    }

    head_idx   = g_ipc_head;
    tail_idx   = g_ipc_tail;
    used_slots = head_idx - tail_idx;

    if (used_slots >= (uint64_t)HERMES_IPC_QUEUE_DEPTH) {
        return -1;
    }

    pool_offset = g_ipc_pool_write_offset;
    pool_end    = pool_offset + size;

    if (pool_end > HERMES_IPC_POOL_SIZE) {
        pool_offset = 0U;
        pool_end    = size;
    }

    if (pool_end > HERMES_IPC_POOL_SIZE) {
        return -1;
    }

    hermes_memcpy(&g_ipc_payload_pool[pool_offset], msg_ptr, size);

    g_ipc_pool_write_offset = pool_end;

    entry = &g_ipc_ring[head_idx & (uint64_t)HERMES_IPC_QUEUE_MASK];

    entry->sender_pid     = 0U;
    entry->target_pid     = target_pid;
    entry->payload_offset = pool_offset;
    entry->payload_size   = size;
    entry->sequence       = g_ipc_sequence;

    g_ipc_sequence++;

    __asm__ volatile ("" : : : "memory");

    g_ipc_head = head_idx + 1ULL;

    return 0;
}

int
hermes_ipc_recv(uint32_t pid, void *out_buf, size_t *out_size)
{
    uint64_t  scan_idx;
    uint64_t  head_idx;
    uint64_t  tail_idx;

    if (g_ipc_initialised == 0U) {
        hermes_ipc_init();
    }

    if (out_buf == NULL || out_size == NULL) {
        return -2;
    }

    head_idx = g_ipc_head;
    tail_idx = g_ipc_tail;

    for (scan_idx = tail_idx; scan_idx < head_idx; scan_idx++) {
        struct ipc_entry *entry =
            &g_ipc_ring[scan_idx & (uint64_t)HERMES_IPC_QUEUE_MASK];

        if (entry->target_pid == pid) {
            if (*out_size < entry->payload_size) {
                *out_size = entry->payload_size;
                return -2;
            }

            hermes_memcpy(out_buf,
                          &g_ipc_payload_pool[entry->payload_offset],
                          entry->payload_size);

            *out_size = entry->payload_size;

            entry->target_pid   = 0xFFFFFFFFU;
            entry->payload_size = 0U;

            if (scan_idx == tail_idx) {
                while (g_ipc_tail < g_ipc_head) {
                    struct ipc_entry *tail_entry =
                        &g_ipc_ring[g_ipc_tail & (uint64_t)HERMES_IPC_QUEUE_MASK];
                    if (tail_entry->target_pid == 0xFFFFFFFFU) {
                        g_ipc_tail++;
                    } else {
                        break;
                    }
                }
            }

            return 0;
        }
    }

    return -1;
}
