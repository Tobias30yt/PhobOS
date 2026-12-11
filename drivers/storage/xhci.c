#include "dma.h"
#include "pci.h"
#include "usb_storage.h"
#include "vmm.h"
#include <stdint.h>

#define TRB_COUNT 64
#define TRB_TYPE(value) ((uint32_t)(value) << 10)
#define TRB_CYCLE 1U
#define TRB_CHAIN (1U << 4)
#define TRB_IOC (1U << 5)
#define TRB_IDT (1U << 6)
#define TRB_DIR_IN (1U << 16)
#define EVENT_CYCLE 1U
#define XHCI_TIMEOUT 10000000U

typedef struct {
    uint64_t parameter;
    uint32_t status;
    uint32_t control;
} XhciTrb;

typedef struct {
    uint64_t address;
    uint32_t size;
    uint32_t reserved;
} XhciErst;

typedef struct {
    XhciTrb *trbs;
    unsigned enqueue;
    unsigned cycle;
    unsigned endpoint;
} XhciRing;

typedef struct {
    volatile uint8_t *registers;
    volatile uint32_t *operational;
    volatile uint32_t *doorbells;
    volatile uint8_t *runtime;
    volatile uint32_t *ports;
    XhciRing command;
    XhciRing event;
    XhciRing control;
    XhciRing bulk_in;
    XhciRing bulk_out;
    uint64_t *device_array;
    uint8_t *device_context;
    uint8_t *input_context;
    uint8_t *config_buffer;
    uint8_t *io_buffer;
    uint8_t *cbw;
    uint8_t *csw;
    unsigned context_size;
    unsigned slot;
    unsigned port;
    unsigned speed;
    unsigned packet_size;
    unsigned bulk_in_id;
    unsigned bulk_out_id;
    unsigned bulk_in_packet;
    unsigned bulk_out_packet;
    unsigned interface_number;
    unsigned configuration;
    uint32_t event_dequeue;
    unsigned event_cycle;
    uint32_t tag;
    UsbStorageInfo info;
    uint8_t active;
} XhciState;

static XhciState controller;

static uint32_t mmio_read32(const volatile uint8_t *base, unsigned offset) {
    return *(const volatile uint32_t *)(base + offset);
}

static void mmio_write32(volatile uint8_t *base, unsigned offset, uint32_t value) {
    *(volatile uint32_t *)(base + offset) = value;
}

static void mmio_write64(volatile uint8_t *base, unsigned offset, uint64_t value) {
    *(volatile uint64_t *)(base + offset) = value;
}

static int wait_mask(volatile uint32_t *reg, uint32_t mask, uint32_t value) {
    for (volatile uint32_t i = 0; i < XHCI_TIMEOUT; ++i)
        if ((*reg & mask) == value)
            return 0;
    return -1;
}

static int handoff_to_os(uint32_t hcc1) {
    unsigned offset = ((hcc1 >> 16) & 0xffff) * 4;
    for (unsigned count = 0; offset && offset + 8 < 0x10000 && count < 256; ++count) {
        uint32_t capability = mmio_read32(controller.registers, offset);
        unsigned id = capability & 0xff;
        unsigned next = (capability >> 8) & 0xff;
        if (id == 1) {
            uint32_t ownership = mmio_read32(controller.registers, offset + 4);
            if (ownership & (1U << 16)) {
                mmio_write32(controller.registers, offset + 4, ownership | (1U << 24));
                for (volatile uint32_t wait = 0; wait < XHCI_TIMEOUT; ++wait)
                    if (!(mmio_read32(controller.registers, offset + 4) & (1U << 16)))
                        return 0;
                return -1;
            }
            mmio_write32(controller.registers, offset + 4, ownership | (1U << 24));
            return 0;
        }
        if (!next)
            break;
        offset += next * 4;
    }
    return 0;
}

static uint32_t *context_words(uint8_t *context, unsigned index) {
    return (uint32_t *)(context + (size_t)index * controller.context_size);
}

static void context_set(uint8_t *context, unsigned index, unsigned word, uint32_t value) {
    context_words(context, index)[word] = value;
}

static int ring_initialize(XhciRing *ring, unsigned endpoint) {
    ring->trbs = dma_alloc(TRB_COUNT * sizeof(XhciTrb), 64);
    if (!ring->trbs)
        return -1;
    ring->enqueue = 0;
    ring->cycle = 1;
    ring->endpoint = endpoint;
    ring->trbs[TRB_COUNT - 1].parameter = (uintptr_t)ring->trbs;
    ring->trbs[TRB_COUNT - 1].control = TRB_TYPE(6) | (1U << 1) | TRB_CYCLE;
    return 0;
}

static void ring_push(XhciRing *ring, uint64_t parameter, uint32_t status, uint32_t control) {
    XhciTrb *trb = &ring->trbs[ring->enqueue];
    trb->parameter = parameter;
    trb->status = status;
    trb->control = (control & ~TRB_CYCLE) | ring->cycle;
    __asm__ volatile("" ::: "memory");
    ring->enqueue++;
    if (ring->enqueue == TRB_COUNT - 1) {
        XhciTrb *link = &ring->trbs[TRB_COUNT - 1];
        link->control = (link->control & ~TRB_CYCLE) | ring->cycle;
        ring->enqueue = 0;
        ring->cycle ^= 1;
    }
}

static int next_event(XhciTrb *result) {
    XhciTrb *event = &controller.event.trbs[controller.event_dequeue];
    __asm__ volatile("" ::: "memory");
    uint32_t event_control = event->control;
    if ((event_control & EVENT_CYCLE) != controller.event_cycle)
        return -1;
    *result = *event;
    controller.event_dequeue++;
    if (controller.event_dequeue == TRB_COUNT) {
        controller.event_dequeue = 0;
        controller.event_cycle ^= 1;
    }
    mmio_write64(controller.runtime, 0x38,
                 (uintptr_t)&controller.event.trbs[controller.event_dequeue] | (1ULL << 3));
    return 0;
}

static int wait_event(unsigned expected_type, XhciTrb *result) {
    for (volatile uint32_t i = 0; i < XHCI_TIMEOUT; ++i) {
        XhciTrb event;
        if (next_event(&event) != 0)
            continue;
        if (((event.control >> 10) & 0x3f) != expected_type)
            continue;
        *result = event;
        return (int)(event.status >> 24);
    }
    return -1;
}

static int command(unsigned type, uint64_t parameter, uint32_t status, unsigned slot,
                   unsigned *result_slot) {
    XhciTrb event;
    ring_push(&controller.command, parameter, status,
              TRB_TYPE(type) | (slot << 24));
    controller.doorbells[0] = 0;
    if (wait_event(33, &event) != 1)
        return -1;
    if (result_slot)
        *result_slot = event.control >> 24;
    return 0;
}

static int transfer_wait(XhciRing *ring) {
    XhciTrb event;
    mmio_write32(controller.registers,
                 mmio_read32(controller.registers, 0x14) + controller.slot * 4, ring->endpoint);
    if (wait_event(32, &event) != 1)
        return -1;
    if (((event.control >> 16) & 0x1f) != ring->endpoint ||
        (event.control >> 24) != controller.slot)
        return -1;
    return 0;
}

static int control_transfer(uint8_t request_type, uint8_t request, uint16_t value,
                            uint16_t index, void *data, uint16_t length) {
    uint64_t setup = (uint64_t)request_type | ((uint64_t)request << 8) |
                     ((uint64_t)value << 16) | ((uint64_t)index << 32) |
                     ((uint64_t)length << 48);
    uint32_t transfer_type = length == 0 ? 0 : (request_type & 0x80) ? 3 : 2;
    ring_push(&controller.control, setup, 8,
              TRB_TYPE(2) | TRB_IDT | TRB_CHAIN | (transfer_type << 16));
    if (length) {
        ring_push(&controller.control, (uintptr_t)data, length,
                  TRB_TYPE(3) | TRB_CHAIN | ((request_type & 0x80) ? TRB_DIR_IN : 0));
    }
    ring_push(&controller.control, 0, 0,
              TRB_TYPE(4) | TRB_IOC | ((!length || !(request_type & 0x80)) ? TRB_DIR_IN : 0));
    return transfer_wait(&controller.control);
}

static int bulk_transfer(XhciRing *ring, void *buffer, uint32_t length) {
    ring_push(ring, (uintptr_t)buffer, length, TRB_TYPE(1) | TRB_IOC);
    return transfer_wait(ring);
}

static uint32_t be32(const uint8_t *p) {
    return (uint32_t)p[0] << 24 | (uint32_t)p[1] << 16 | (uint32_t)p[2] << 8 | p[3];
}

static uint32_t le32(const uint8_t *p) {
    return (uint32_t)p[0] | (uint32_t)p[1] << 8 | (uint32_t)p[2] << 16 |
           (uint32_t)p[3] << 24;
}

static uint64_t le64(const uint8_t *p) {
    return (uint64_t)le32(p) | (uint64_t)le32(p + 4) << 32;
}

static void put_le32(uint8_t *p, uint32_t value) {
    p[0] = (uint8_t)value;
    p[1] = (uint8_t)(value >> 8);
    p[2] = (uint8_t)(value >> 16);
    p[3] = (uint8_t)(value >> 24);
}

static int bot_command(uint8_t *cdb, unsigned cdb_size, uint32_t transfer_size, int input) {
    if (cdb_size > 16 || !controller.cbw || !controller.csw || !controller.io_buffer)
        return -1;
    uint8_t *cbw = controller.cbw;
    for (unsigned i = 0; i < 31; ++i)
        cbw[i] = 0;
    put_le32(cbw, 0x43425355);
    put_le32(cbw + 4, ++controller.tag);
    put_le32(cbw + 8, transfer_size);
    cbw[12] = input ? 0x80 : 0;
    cbw[14] = (uint8_t)cdb_size;
    for (unsigned i = 0; i < cdb_size; ++i)
        cbw[15 + i] = cdb[i];
    if (bulk_transfer(&controller.bulk_out, cbw, 31) != 0)
        return -1;
    if (transfer_size &&
        bulk_transfer(input ? &controller.bulk_in : &controller.bulk_out, controller.io_buffer,
                      transfer_size) != 0)
        return -1;
    if (bulk_transfer(&controller.bulk_in, controller.csw, 13) != 0 ||
        le32(controller.csw) != 0x53425355 || controller.csw[12] != 0)
        return -1;
    return 0;
}

static int mass_storage_read(uint64_t lba, uint8_t data[512]) {
    if (lba > 0xffffffffULL || !controller.active ||
        lba >= controller.info.sector_count || controller.info.sector_size != 512)
        return -1;
    uint8_t cdb[10] = {0};
    cdb[0] = 0x28;
    cdb[2] = (uint8_t)(lba >> 24);
    cdb[3] = (uint8_t)(lba >> 16);
    cdb[4] = (uint8_t)(lba >> 8);
    cdb[5] = (uint8_t)lba;
    cdb[8] = 1;
    if (bot_command(cdb, sizeof(cdb), 512, 1) != 0)
        return -1;
    for (unsigned i = 0; i < 512; ++i)
        data[i] = controller.io_buffer[i];
    return 0;
}

static int detect_filesystem(UsbStoragePartition *partition) {
    uint8_t sector[512] __attribute__((aligned(8)));
    if (mass_storage_read(partition->first_sector, sector) != 0 ||
        sector[510] != 0x55 || sector[511] != 0xaa)
        return -1;
    const uint8_t *name = sector + 3;
    if (name[0] == 'N' && name[1] == 'T' && name[2] == 'F' && name[3] == 'S') {
        const char fs[] = "NTFS";
        for (unsigned i = 0; i < sizeof(fs); ++i)
            partition->filesystem[i] = fs[i];
    } else if (name[0] == 'E' && name[1] == 'X' && name[2] == 'F' && name[3] == 'A' &&
               name[4] == 'T') {
        const char fs[] = "exFAT";
        for (unsigned i = 0; i < sizeof(fs); ++i)
            partition->filesystem[i] = fs[i];
    } else if (sector[82] == 'F' && sector[83] == 'A' && sector[84] == 'T' &&
               sector[85] == '3' && sector[86] == '2') {
        const char fs[] = "FAT32";
        for (unsigned i = 0; i < sizeof(fs); ++i)
            partition->filesystem[i] = fs[i];
    } else {
        const char fs[] = "Unknown";
        for (unsigned i = 0; i < sizeof(fs); ++i)
            partition->filesystem[i] = fs[i];
    }
    return 0;
}

static void add_partition(uint64_t first, uint64_t last, uint8_t type) {
    if (!first || last < first || last >= controller.info.sector_count ||
        controller.info.partition_count >= USB_STORAGE_PARTITIONS_MAX)
        return;
    UsbStoragePartition *partition =
        &controller.info.partitions[controller.info.partition_count++];
    partition->type = type;
    partition->first_sector = first;
    partition->sector_count = last - first + 1;
    detect_filesystem(partition);
}

static void scan_partitions(void) {
    uint8_t sector[512] __attribute__((aligned(8)));
    if (mass_storage_read(0, sector) != 0 || sector[510] != 0x55 || sector[511] != 0xaa)
        return;
    int protective = 0;
    for (unsigned i = 0; i < 4; ++i) {
        const uint8_t *entry = sector + 446 + i * 16;
        uint8_t type = entry[4];
        uint32_t first = le32(entry + 8);
        uint32_t count = le32(entry + 12);
        if (type == 0xee)
            protective = 1;
        if (type && type != 0xee && count)
            add_partition(first, (uint64_t)first + count - 1, type);
    }
    if (!protective || mass_storage_read(1, sector) != 0 ||
        sector[0] != 'E' || sector[1] != 'F' || sector[2] != 'I' || sector[3] != ' ' ||
        sector[4] != 'P' || sector[5] != 'A' || sector[6] != 'R' || sector[7] != 'T')
        return;
    uint64_t entries_lba = le64(sector + 72);
    uint32_t entry_count = le32(sector + 80);
    uint32_t entry_size = le32(sector + 84);
    if (entry_size != 128 || !entry_count || entries_lba >= controller.info.sector_count)
        return;
    if (entry_count > 32)
        entry_count = 32;
    for (uint32_t i = 0; i < entry_count &&
                         controller.info.partition_count < USB_STORAGE_PARTITIONS_MAX;
         ++i) {
        uint64_t entry_lba = entries_lba + i / 4;
        if (entry_lba >= controller.info.sector_count ||
            mass_storage_read(entry_lba, sector) != 0)
            return;
        const uint8_t *entry = sector + (i % 4) * 128;
        int empty = 1;
        for (unsigned b = 0; b < 16; ++b)
            if (entry[b]) {
                empty = 0;
                break;
            }
        if (!empty)
            add_partition(le64(entry + 32), le64(entry + 40), 0);
    }
}

static int set_endpoint_context(uint8_t *context, unsigned endpoint_id, unsigned type,
                                unsigned packet_size, XhciRing *ring) {
    if (endpoint_id < 2 || endpoint_id > 31 || !ring || !ring->trbs)
        return -1;
    context_set(context, endpoint_id + 1, 1,
                (3U << 1) | (type << 3) | (packet_size << 16));
    context_words(context, endpoint_id + 1)[2] = (uintptr_t)ring->trbs | 1;
    context_words(context, endpoint_id + 1)[4] = packet_size;
    return 0;
}

static int configure_mass_storage(const uint8_t *descriptor, unsigned total_size) {
    int current_interface = -1;
    unsigned interface_class = 0, subclass = 0, protocol = 0;
    unsigned bulk_in = 0, bulk_out = 0, packet_in = 0, packet_out = 0;
    unsigned configuration = 0;
    for (unsigned offset = 0; offset + 2 <= total_size;) {
        unsigned length = descriptor[offset];
        unsigned type = descriptor[offset + 1];
        if (length < 2 || offset + length > total_size)
            return -1;
        if (type == 2 && length >= 6)
            configuration = descriptor[offset + 5];
        else if (type == 4 && length >= 9 && descriptor[offset + 3] == 0) {
            current_interface = descriptor[offset + 2];
            interface_class = descriptor[offset + 5];
            subclass = descriptor[offset + 6];
            protocol = descriptor[offset + 7];
            bulk_in = bulk_out = packet_in = packet_out = 0;
        } else if (type == 5 && length >= 7 && current_interface >= 0 &&
                   interface_class == 8 && subclass == 6 && protocol == 0x50 &&
                   (descriptor[offset + 3] & 3) == 2) {
            unsigned address = descriptor[offset + 2];
            unsigned endpoint = address & 0x0f;
            unsigned packet = descriptor[offset + 4] | (unsigned)descriptor[offset + 5] << 8;
            if (!endpoint || !packet)
                return -1;
            if (address & 0x80) {
                bulk_in = 2 * endpoint + 1;
                packet_in = packet;
            } else {
                bulk_out = 2 * endpoint;
                packet_out = packet;
            }
            if (bulk_in && bulk_out) {
                controller.interface_number = (unsigned)current_interface;
                controller.configuration = configuration;
                controller.bulk_in_id = bulk_in;
                controller.bulk_out_id = bulk_out;
                controller.bulk_in_packet = packet_in;
                controller.bulk_out_packet = packet_out;
                return 0;
            }
        }
        offset += length;
    }
    return -1;
}

static int setup_endpoints(void) {
    unsigned max_endpoint = controller.bulk_in_id > controller.bulk_out_id
                                ? controller.bulk_in_id
                                : controller.bulk_out_id;
    context_set(controller.input_context, 0, 1,
                (1U << 0) | (1U << controller.bulk_in_id) |
                    (1U << controller.bulk_out_id));
    context_set(controller.input_context, 1, 0,
                (controller.speed << 20) | (max_endpoint << 27));
    context_set(controller.input_context, 1, 1, controller.port << 16);
    if (ring_initialize(&controller.bulk_in, controller.bulk_in_id) ||
        ring_initialize(&controller.bulk_out, controller.bulk_out_id) ||
        set_endpoint_context(controller.input_context, controller.bulk_in_id, 6,
                             controller.bulk_in_packet, &controller.bulk_in) ||
        set_endpoint_context(controller.input_context, controller.bulk_out_id, 2,
                             controller.bulk_out_packet, &controller.bulk_out))
        return -1;
    if (command(12, (uintptr_t)controller.input_context, 0, controller.slot, 0))
        return -1;
    if (control_transfer(0x00, 9, (uint16_t)controller.configuration, 0, 0, 0))
        return -1;
    controller.control.endpoint = 1;
    return 0;
}

static int probe_mass_storage(void) {
    controller.device_context =
        dma_alloc(33 * controller.context_size, 64);
    controller.input_context =
        dma_alloc(33 * controller.context_size, 64);
    controller.config_buffer = dma_alloc(512, 64);
    controller.io_buffer = dma_alloc(512, 64);
    controller.cbw = dma_alloc(64, 64);
    controller.csw = dma_alloc(64, 64);
    if (!controller.device_array || !controller.device_context || !controller.input_context ||
        !controller.config_buffer || !controller.io_buffer || !controller.cbw || !controller.csw ||
        ring_initialize(&controller.control, 1))
        return -1;

    uint32_t *hcs = (uint32_t *)(controller.registers + 4);
    unsigned max_slots = hcs[0] & 0xff;
    if (!max_slots || command(9, 0, 0, 0, &controller.slot) || !controller.slot ||
        controller.slot > max_slots)
        return -1;
    controller.device_array[controller.slot] = (uintptr_t)controller.device_context;

    unsigned mps = controller.speed == 3 ? 64 : controller.speed >= 4 ? 512 : 8;
    uint32_t control_word = (3U << 1) | (4U << 3) | (mps << 16);
    context_set(controller.input_context, 0, 1, (1U << 0) | (1U << 1));
    context_set(controller.input_context, 1, 0, (controller.speed << 20) | (1U << 27));
    context_set(controller.input_context, 1, 1, controller.port << 16);
    context_set(controller.input_context, 2, 1, control_word);
    context_words(controller.input_context, 2)[2] = (uintptr_t)controller.control.trbs | 1;
    context_words(controller.input_context, 2)[4] = 8;
    if (command(11, (uintptr_t)controller.input_context, 0, controller.slot, 0))
        return -1;
    controller.control.endpoint = 1;

    uint8_t first[8] __attribute__((aligned(8)));
    if (control_transfer(0x80, 6, 0x0100, 0, first, sizeof(first)))
        return -1;
    unsigned descriptor_packet = first[7];
    if (controller.speed >= 4)
        descriptor_packet = 1U << descriptor_packet;
    if (!descriptor_packet || descriptor_packet > 1024)
        return -1;
    if (descriptor_packet != mps) {
        controller.packet_size = descriptor_packet;
        context_set(controller.input_context, 0, 1, 1U << 1);
        context_set(controller.input_context, 2, 1,
                    (3U << 1) | (4U << 3) | (descriptor_packet << 16));
        context_words(controller.input_context, 2)[2] = (uintptr_t)controller.control.trbs | 1;
        context_words(controller.input_context, 2)[4] = 8;
        if (command(13, (uintptr_t)controller.input_context, 0, controller.slot, 0))
            return -1;
    }
    controller.packet_size = descriptor_packet;

    uint8_t device_descriptor[18] __attribute__((aligned(8)));
    if (control_transfer(0x80, 6, 0x0100, 0, device_descriptor, sizeof(device_descriptor)))
        return -1;
    if (device_descriptor[0] < sizeof(device_descriptor) || device_descriptor[1] != 1)
        return -1;
    if (control_transfer(0x80, 6, 0x0200, 0, controller.config_buffer, 9))
        return -1;
    unsigned total_size = controller.config_buffer[2] |
                          (unsigned)controller.config_buffer[3] << 8;
    if (total_size < 9 || total_size > 512)
        return -1;
    if (control_transfer(0x80, 6, 0x0200, 0, controller.config_buffer, (uint16_t)total_size))
        return -1;
    if (configure_mass_storage(controller.config_buffer, total_size))
        return -1;
    if (setup_endpoints())
        return -1;

    uint8_t cdb[16] = {0x12, 0, 0, 0, 36, 0};
    if (bot_command(cdb, 6, 36, 1) != 0)
        return -1;
    for (unsigned i = 0; i < 8; ++i) {
        uint8_t c = controller.io_buffer[8 + i];
        controller.info.vendor[i] = c >= 32 && c <= 126 ? (char)c : ' ';
    }
    controller.info.vendor[8] = 0;
    for (unsigned i = 0; i < 16; ++i) {
        uint8_t c = controller.io_buffer[16 + i];
        controller.info.product[i] = c >= 32 && c <= 126 ? (char)c : ' ';
    }
    controller.info.product[16] = 0;

    for (unsigned i = 0; i < 16; ++i)
        cdb[i] = 0;
    cdb[0] = 0x25;
    if (bot_command(cdb, 10, 8, 1) != 0)
        return -1;
    uint32_t last_lba = be32(controller.io_buffer);
    controller.info.sector_size = be32(controller.io_buffer + 4);
    if (last_lba == 0xffffffff || controller.info.sector_size != 512)
        return -1;
    controller.info.sector_count = (uint64_t)last_lba + 1;
    controller.active = 1;
    scan_partitions();
    return 0;
}

static int initialize_controller(void) {
    PciDevice device;
    if (pci_find_class(0x0c, 0x03, 0x30, &device) != 0 ||
        pci_enable_mmio_bus_master(&device) != 0)
        return -1;
    uint64_t bar = pci_mmio_bar(&device, 0);
    if (!bar)
        return -1;
    controller.registers = vmm_map_mmio(bar, 0x10000);
    if (!controller.registers)
        return -1;
    unsigned cap_length = controller.registers[0];
    if (cap_length < 0x20 || cap_length > 0x100)
        return -1;
    controller.operational = (volatile uint32_t *)(controller.registers + cap_length);
    uint32_t hcs1 = mmio_read32(controller.registers, 4);
    uint32_t hcs2 = mmio_read32(controller.registers, 8);
    uint32_t hcc1 = mmio_read32(controller.registers, 0x10);
    unsigned max_ports = hcs1 >> 24;
    if (!max_ports || !(controller.operational[2] & 1))
        return -1;
    controller.context_size = (hcc1 & (1U << 2)) ? 64 : 32;
    unsigned doorbell_offset = mmio_read32(controller.registers, 0x14) & ~3U;
    unsigned runtime_offset = mmio_read32(controller.registers, 0x18) & ~0x1fU;
    if (doorbell_offset >= 0x10000 ||
        doorbell_offset + ((hcs1 & 0xff) + 1U) * 4U > 0x10000 ||
        runtime_offset >= 0x10000 ||
        runtime_offset + 0x40 >= 0x10000 ||
        cap_length + 0x400 + max_ports * 0x10 >= 0x10000)
        return -1;
    controller.doorbells = (volatile uint32_t *)(controller.registers + doorbell_offset);
    controller.runtime = controller.registers + runtime_offset;
    if (handoff_to_os(hcc1) != 0)
        return -1;

    uint32_t command_reg = controller.operational[0];
    controller.operational[0] = command_reg & ~((1U << 2) | (1U << 1) | 1U);
    if (wait_mask(&controller.operational[1], 1U, 1U) != 0)
        return -1;
    controller.operational[0] |= 1U << 1;
    if (wait_mask(&controller.operational[0], 1U << 1, 0) != 0 ||
        wait_mask(&controller.operational[1], 1U << 11, 0) != 0)
        return -1;
    if (dma_remaining() < 0x10000)
        return -1;
    unsigned scratchpad_count = ((hcs2 >> 21) & 0x1f) | (((hcs2 >> 27) & 0x1f) << 5);
    controller.device_array = dma_alloc(256 * sizeof(uint64_t), 64);
    if (!controller.device_array)
        return -1;
    if (scratchpad_count) {
        uint64_t *scratchpads = dma_alloc(scratchpad_count * sizeof(uint64_t), 64);
        if (!scratchpads)
            return -1;
        for (unsigned i = 0; i < scratchpad_count; ++i) {
            void *page = dma_alloc(4096, 4096);
            if (!page)
                return -1;
            scratchpads[i] = (uintptr_t)page;
        }
        controller.device_array[0] = (uintptr_t)scratchpads;
    }
    controller.command.trbs = dma_alloc(TRB_COUNT * sizeof(XhciTrb), 64);
    controller.event.trbs = dma_alloc(TRB_COUNT * sizeof(XhciTrb), 64);
    XhciErst *erst = dma_alloc(sizeof(XhciErst), 64);
    if (!controller.command.trbs || !controller.event.trbs || !erst)
        return -1;
    controller.command.enqueue = 0;
    controller.command.cycle = 1;
    controller.event_dequeue = 0;
    controller.event_cycle = 1;
    controller.command.trbs[TRB_COUNT - 1].parameter = (uintptr_t)controller.command.trbs;
    controller.command.trbs[TRB_COUNT - 1].control = TRB_TYPE(6) | (1U << 1) | TRB_CYCLE;
    erst->address = (uintptr_t)controller.event.trbs;
    erst->size = TRB_COUNT;

    controller.operational[2] = 1;
    mmio_write64((volatile uint8_t *)controller.operational, 0x30,
                 (uintptr_t)controller.device_array);
    mmio_write64((volatile uint8_t *)controller.operational, 0x18,
                 (uintptr_t)controller.command.trbs | 1);
    mmio_write32(controller.runtime, 0x20, 1U << 1);
    mmio_write32(controller.runtime, 0x28, 1);
    mmio_write64(controller.runtime, 0x30, (uintptr_t)erst);
    mmio_write64(controller.runtime, 0x38, (uintptr_t)controller.event.trbs | (1ULL << 3));
    controller.operational[0] = 1;
    if (wait_mask(&controller.operational[1], 1U, 0) != 0)
        return -1;
    controller.ports = (volatile uint32_t *)(controller.registers + cap_length + 0x400);

    for (unsigned port = 1; port <= max_ports; ++port) {
        volatile uint32_t *portsc = &controller.ports[(port - 1) * 4];
        uint32_t status = *portsc;
        if (!(status & 1))
            continue;
        if ((hcc1 & (1U << 3)) && !(status & (1U << 9))) {
            *portsc = 1U << 9;
            for (volatile uint32_t settle = 0; settle < 100000; ++settle)
                ;
        }
        *portsc = (1U << 9) | (1U << 4);
        int reset_done = 0;
        for (volatile uint32_t wait = 0; wait < XHCI_TIMEOUT; ++wait) {
            status = *portsc;
            if (!(status & (1U << 4))) {
                reset_done = 1;
                break;
            }
        }
        status = *portsc;
        if (!reset_done || !(status & (1U << 1)))
            continue;
        controller.port = port;
        controller.speed = (status >> 10) & 0x0f;
        if (!controller.speed || controller.speed > 5)
            continue;
        if (!probe_mass_storage())
            return 0;
        controller.active = 0;
        if (controller.slot) {
            unsigned failed_slot = controller.slot;
            command(10, 0, 0, failed_slot, 0);
            controller.device_array[failed_slot] = 0;
            controller.slot = 0;
        }
    }
    return -1;
}

int usb_storage_init(void) {
    controller = (XhciState){0};
    if (initialize_controller() != 0) {
        controller.active = 0;
        return -1;
    }
    return 0;
}

unsigned usb_storage_count(void) { return controller.active ? 1 : 0; }

int usb_storage_get_info(unsigned index, UsbStorageInfo *info) {
    if (index || !info || !controller.active)
        return -1;
    *info = controller.info;
    return 0;
}

int usb_storage_read_sector(unsigned index, uint64_t lba, void *buffer) {
    if (index || !buffer || !controller.active)
        return -1;
    return mass_storage_read(lba, buffer);
}
