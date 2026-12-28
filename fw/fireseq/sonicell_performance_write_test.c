#include "sonicell_performance_write.h"
#include "roland_sysex.h"

#include <assert.h>
#include <stdio.h>
#include <string.h>

int main(void)
{
    sonicell_performance_write_block_t block;
    uint8_t request[17], address[4], incoming[SONICELL_PERFORMANCE_WRITE_MAX_SYSEX];
    uint8_t remapped[SONICELL_PERFORMANCE_WRITE_MAX_SYSEX];
    const uint16_t expected_sizes[6] = {0x38u,0x91u,0x54u,0x53u,0x91u,0x91u};
    const uint8_t expected_offsets[6] = {0u,2u,4u,6u,8u,10u};
    unsigned total = 0u;

    for (unsigned i = 0; i < SONICELL_PERFORMANCE_WRITE_BLOCK_COUNT; ++i) {
        assert(sonicell_performance_write_block(i, &block));
        total += block.size;
        if (i < 6u) {
            assert(block.size == expected_sizes[i]);
            assert(block.offset[2] == expected_offsets[i]);
        } else if (i <= 21u) {
            assert(block.size == 0x0cu);
            assert(block.offset[2] == 0x10u + i - 6u);
        } else if (i <= 37u) {
            assert(block.size == 0x31u);
            assert(block.offset[2] == 0x20u + i - 22u);
        } else {
            assert(block.size == 0x58u && block.offset[2] == 0x60u);
        }
    }
    assert(total == SONICELL_PERFORMANCE_WRITE_TOTAL_BYTES);
    assert(!sonicell_performance_write_block(39u, &block));

    assert(sonicell_performance_write_request_build(request, sizeof request, 0x10u, 1u) == 17u);
    assert(request[7] == 0x10u && request[8] == 0u && request[9] == 2u && request[10] == 0u);
    assert(request[11] == 0u && request[12] == 0u && request[13] == 1u && request[14] == 17u);
    assert(request[16] == 0xf7u);
    assert(sonicell_performance_write_request_build(request, sizeof request - 1u, 0x10u, 1u) == 0u);
    assert(sonicell_performance_write_request_build(request, sizeof request, 0x80u, 1u) == 0u);
    assert(sonicell_performance_write_request_build(request, sizeof request, 0x10u, 39u) == 0u);

    assert(sonicell_performance_write_destination(5u, 1u, address));
    assert(address[0] == 0x20u && address[1] == 5u && address[2] == 2u && address[3] == 0u);
    assert(sonicell_performance_write_destination(63u, 38u, address));
    assert(address[0] == 0x20u && address[1] == 63u && address[2] == 0x60u && address[3] == 0u);
    assert(!sonicell_performance_write_destination(64u, 0u, address));

    /* Test a partial MFX1 response packet at offset 100 and its remapped address. */
    {
        uint8_t payload[17];
        for (unsigned i = 0; i < sizeof payload; ++i) payload[i] = (uint8_t)(i + 1u);
        const uint8_t partial_address[4] = {0x10u,0u,2u,100u};
        size_t n = sonicell_dt1_build(incoming, sizeof incoming, 0x10u,
                                      partial_address, payload, sizeof payload);
        assert(n == sizeof payload + 13u);
        n = sonicell_performance_write_remap_dt1(remapped, sizeof remapped,
                                                  incoming, n, 0x10u, 5u, 1u);
        assert(n == sizeof payload + 13u);
        assert(remapped[7] == 0x20u && remapped[8] == 5u &&
               remapped[9] == 2u && remapped[10] == 100u);
        assert(memcmp(remapped + 11u, payload, sizeof payload) == 0);
        incoming[10] = 101u; /* corrupt address without updating checksum */
        assert(sonicell_performance_write_remap_dt1(remapped, sizeof remapped,
                                                     incoming, sizeof payload + 13u,
                                                     0x10u, 5u, 1u) == 0u);
    }

    /* Exercise a complete source -> destination -> readback transaction. */
    {
        sonicell_performance_write_transfer_t transfer;
        uint8_t packet[SONICELL_PERFORMANCE_WRITE_MAX_SYSEX];
        uint8_t payload[0x38u];
        uint8_t source_address[4] = {0x10u,0u,0u,0u};
        uint8_t destination_address[4] = {0x20u,5u,0u,0u};
        for (unsigned i = 0; i < sizeof payload; ++i) payload[i] = (uint8_t)(i & 0x7fu);
        assert(sonicell_performance_write_transfer_begin(&transfer, 0x10u, 5u));
        assert(transfer.phase == SONICELL_PW_SEND_SOURCE);
        size_t n = sonicell_performance_write_transfer_poll(&transfer, 10u, packet, sizeof packet);
        assert(n == 17u && packet[6] == 0x11u);
        sonicell_performance_write_transfer_mark_sent(&transfer, 10u);
        n = sonicell_dt1_build(packet, sizeof packet, 0x10u,
                               source_address, payload, sizeof payload);
        assert(sonicell_performance_write_transfer_receive(&transfer, packet, n));
        assert(transfer.phase == SONICELL_PW_SEND_DESTINATION);
        assert(sonicell_performance_write_transfer_poll(&transfer, 20u, packet, sizeof packet) == 0u);
        n = sonicell_performance_write_transfer_poll(&transfer, 30u, packet, sizeof packet);
        assert(n == sizeof payload + 13u && packet[6] == 0x12u);
        assert(memcmp(packet + 7u, destination_address, 4u) == 0);
        assert(memcmp(packet + 11u, payload, sizeof payload) == 0);
        sonicell_performance_write_transfer_mark_sent(&transfer, 30u);
        assert(sonicell_performance_write_transfer_poll(&transfer, 49u, packet, sizeof packet) == 0u);
        n = sonicell_performance_write_transfer_poll(&transfer, 50u, packet, sizeof packet);
        assert(n == 17u && packet[6] == 0x11u);
        assert(memcmp(packet + 7u, destination_address, 4u) == 0);
        sonicell_performance_write_transfer_mark_sent(&transfer, 50u);
        n = sonicell_dt1_build(packet, sizeof packet, 0x10u,
                               destination_address, payload, sizeof payload);
        assert(sonicell_performance_write_transfer_receive(&transfer, packet, n));
        assert(transfer.phase == SONICELL_PW_SEND_SOURCE);
        assert(sonicell_performance_write_transfer_completed(&transfer) == 1u);
        /* A timeout retries a request twice, then fails closed. */
        n = sonicell_performance_write_transfer_poll(&transfer, 70u, packet, sizeof packet);
        assert(n == 17u);
        sonicell_performance_write_transfer_mark_sent(&transfer, 70u);
        n = sonicell_performance_write_transfer_poll(&transfer, 1070u, packet, sizeof packet);
        assert(n == 17u);
        sonicell_performance_write_transfer_mark_sent(&transfer, 1070u);
        n = sonicell_performance_write_transfer_poll(&transfer, 2070u, packet, sizeof packet);
        assert(n == 17u);
        sonicell_performance_write_transfer_mark_sent(&transfer, 2070u);
        assert(sonicell_performance_write_transfer_poll(&transfer, 3070u, packet, sizeof packet) == 0u);
        assert(transfer.phase == SONICELL_PW_FAILED);
    }

    /* Run all 39 blocks through source request, destination DT1 and readback. */
    {
        sonicell_performance_write_transfer_t transfer;
        uint8_t packet[SONICELL_PERFORMANCE_WRITE_MAX_SYSEX];
        uint8_t payload[SONICELL_PERFORMANCE_WRITE_MAX_DATA];
        uint32_t now = 100u;
        assert(sonicell_performance_write_transfer_begin(&transfer, 0x10u, 17u));
        for (unsigned i = 0; i < SONICELL_PERFORMANCE_WRITE_BLOCK_COUNT; ++i) {
            uint8_t source_address[4] = {0x10u,0u,0u,0u};
            uint8_t destination[4];
            assert(sonicell_performance_write_block(i, &block));
            source_address[2] = block.offset[2];
            source_address[3] = block.offset[3];
            for (unsigned j = 0; j < block.size; ++j)
                payload[j] = (uint8_t)((i * 13u + j) & 0x7fu);

            size_t n = sonicell_performance_write_transfer_poll(
                &transfer, now, packet, sizeof packet);
            assert(n == 17u && packet[6] == 0x11u);
            assert(memcmp(packet + 7u, source_address, 4u) == 0);
            sonicell_performance_write_transfer_mark_sent(&transfer, now);
            n = sonicell_dt1_build(packet, sizeof packet, 0x10u,
                                   source_address, payload, block.size);
            assert(n == (size_t)block.size + 13u);
            assert(sonicell_performance_write_transfer_receive(&transfer, packet, n));

            now += 20u;
            n = sonicell_performance_write_transfer_poll(
                &transfer, now, packet, sizeof packet);
            assert(n == (size_t)block.size + 13u && packet[6] == 0x12u);
            assert(sonicell_performance_write_destination(17u, i, destination));
            assert(memcmp(packet + 7u, destination, 4u) == 0);
            assert(memcmp(packet + 11u, payload, block.size) == 0);
            sonicell_performance_write_transfer_mark_sent(&transfer, now);

            now += 20u;
            n = sonicell_performance_write_transfer_poll(
                &transfer, now, packet, sizeof packet);
            assert(n == 17u && packet[6] == 0x11u);
            assert(memcmp(packet + 7u, destination, 4u) == 0);
            sonicell_performance_write_transfer_mark_sent(&transfer, now);
            n = sonicell_dt1_build(packet, sizeof packet, 0x10u,
                                   destination, payload, block.size);
            assert(sonicell_performance_write_transfer_receive(&transfer, packet, n));
            assert(sonicell_performance_write_transfer_completed(&transfer) == i + 1u);
            now += 20u;
        }
        assert(transfer.phase == SONICELL_PW_DONE);
        assert(sonicell_performance_write_transfer_completed(&transfer) ==
               SONICELL_PERFORMANCE_WRITE_BLOCK_COUNT);
    }

    /* Reject unrelated, malformed and incomplete source replies without advancing. */
    {
        sonicell_performance_write_transfer_t transfer;
        uint8_t packet[SONICELL_PERFORMANCE_WRITE_MAX_SYSEX];
        uint8_t payload[0x38u] = {0};
        const uint8_t source[4] = {0x10u,0u,0u,0u};
        const uint8_t wrong_source[4] = {0x10u,0u,0u,1u};
        assert(sonicell_performance_write_transfer_begin(&transfer, 0x10u, 3u));
        assert(sonicell_performance_write_transfer_poll(&transfer, 0u, packet, sizeof packet) == 17u);
        sonicell_performance_write_transfer_mark_sent(&transfer, 0u);

        size_t n = sonicell_dt1_build(packet, sizeof packet, 0x10u,
                                      wrong_source, payload, sizeof payload);
        assert(!sonicell_performance_write_transfer_receive(&transfer, packet, n));
        assert(transfer.phase == SONICELL_PW_WAIT_SOURCE);
        n = sonicell_dt1_build(packet, sizeof packet, 0x11u,
                               source, payload, sizeof payload);
        assert(!sonicell_performance_write_transfer_receive(&transfer, packet, n));
        assert(transfer.phase == SONICELL_PW_WAIT_SOURCE);
        n = sonicell_dt1_build(packet, sizeof packet, 0x10u,
                               source, payload, sizeof payload - 1u);
        assert(!sonicell_performance_write_transfer_receive(&transfer, packet, n));
        assert(transfer.phase == SONICELL_PW_WAIT_SOURCE);
        n = sonicell_dt1_build(packet, sizeof packet, 0x10u,
                               source, payload, sizeof payload);
        packet[n - 2u] ^= 1u; /* invalid Roland checksum */
        assert(!sonicell_performance_write_transfer_receive(&transfer, packet, n));
        assert(transfer.phase == SONICELL_PW_WAIT_SOURCE);

        n = sonicell_dt1_build(packet, sizeof packet, 0x10u,
                               source, payload, sizeof payload);
        assert(sonicell_performance_write_transfer_receive(&transfer, packet, n));
        assert(transfer.phase == SONICELL_PW_SEND_DESTINATION);
    }

    /* A mismatched destination readback must fail, never advance the block. */
    {
        sonicell_performance_write_transfer_t transfer;
        uint8_t packet[SONICELL_PERFORMANCE_WRITE_MAX_SYSEX];
        uint8_t payload[0x38u] = {0};
        uint8_t changed[0x38u] = {0};
        const uint8_t source[4] = {0x10u,0u,0u,0u};
        uint8_t destination[4];
        assert(sonicell_performance_write_transfer_begin(&transfer, 0x10u, 9u));
        assert(sonicell_performance_write_transfer_poll(&transfer, 0u, packet, sizeof packet) == 17u);
        sonicell_performance_write_transfer_mark_sent(&transfer, 0u);
        size_t n = sonicell_dt1_build(packet, sizeof packet, 0x10u,
                                      source, payload, sizeof payload);
        assert(sonicell_performance_write_transfer_receive(&transfer, packet, n));
        assert(sonicell_performance_write_destination(9u, 0u, destination));
        assert(sonicell_performance_write_transfer_poll(&transfer, 20u, packet, sizeof packet) ==
               sizeof payload + 13u);
        sonicell_performance_write_transfer_mark_sent(&transfer, 20u);
        assert(sonicell_performance_write_transfer_poll(&transfer, 40u, packet, sizeof packet) == 17u);
        sonicell_performance_write_transfer_mark_sent(&transfer, 40u);
        changed[7] = 1u;
        n = sonicell_dt1_build(packet, sizeof packet, 0x10u,
                               destination, changed, sizeof changed);
        assert(!sonicell_performance_write_transfer_receive(&transfer, packet, n));
        assert(transfer.phase == SONICELL_PW_FAILED);
        assert(sonicell_performance_write_transfer_completed(&transfer) == 0u);
    }

    /* Verify-phase timeout retries twice, then fails without completing the block. */
    {
        sonicell_performance_write_transfer_t transfer;
        uint8_t packet[SONICELL_PERFORMANCE_WRITE_MAX_SYSEX];
        uint8_t payload[0x38u] = {0};
        const uint8_t source[4] = {0x10u,0u,0u,0u};
        assert(sonicell_performance_write_transfer_begin(&transfer, 0x10u, 1u));
        assert(sonicell_performance_write_transfer_poll(&transfer, 0u, packet, sizeof packet) == 17u);
        sonicell_performance_write_transfer_mark_sent(&transfer, 0u);
        size_t n = sonicell_dt1_build(packet, sizeof packet, 0x10u,
                                      source, payload, sizeof payload);
        assert(sonicell_performance_write_transfer_receive(&transfer, packet, n));
        assert(sonicell_performance_write_transfer_poll(&transfer, 20u, packet, sizeof packet) ==
               sizeof payload + 13u);
        sonicell_performance_write_transfer_mark_sent(&transfer, 20u);
        assert(sonicell_performance_write_transfer_poll(&transfer, 40u, packet, sizeof packet) == 17u);
        sonicell_performance_write_transfer_mark_sent(&transfer, 40u);
        assert(sonicell_performance_write_transfer_poll(&transfer, 1040u, packet, sizeof packet) == 17u);
        sonicell_performance_write_transfer_mark_sent(&transfer, 1040u);
        assert(sonicell_performance_write_transfer_poll(&transfer, 2040u, packet, sizeof packet) == 17u);
        sonicell_performance_write_transfer_mark_sent(&transfer, 2040u);
        assert(sonicell_performance_write_transfer_poll(&transfer, 3040u, packet, sizeof packet) == 0u);
        assert(transfer.phase == SONICELL_PW_FAILED);
        assert(sonicell_performance_write_transfer_completed(&transfer) == 0u);
    }

    /* Cancellation is terminal for the current transaction and permits a clean restart. */
    {
        sonicell_performance_write_transfer_t transfer;
        uint8_t packet[SONICELL_PERFORMANCE_WRITE_MAX_SYSEX];
        uint8_t payload[0x38u] = {0};
        const uint8_t source[4] = {0x10u,0u,0u,0u};

        /* Cancel before the first request is sent. */
        assert(sonicell_performance_write_transfer_begin(&transfer, 0x10u, 4u));
        sonicell_performance_write_transfer_cancel(&transfer);
        assert(transfer.phase == SONICELL_PW_IDLE);
        assert(sonicell_performance_write_transfer_poll(&transfer, 0u, packet, sizeof packet) == 0u);
        assert(!sonicell_performance_write_transfer_receive(&transfer, packet, 0u));

        /* Cancel while waiting for source readback. Late replies must be ignored. */
        assert(sonicell_performance_write_transfer_begin(&transfer, 0x10u, 4u));
        assert(sonicell_performance_write_transfer_poll(&transfer, 10u, packet, sizeof packet) == 17u);
        sonicell_performance_write_transfer_mark_sent(&transfer, 10u);
        sonicell_performance_write_transfer_cancel(&transfer);
        size_t n = sonicell_dt1_build(packet, sizeof packet, 0x10u,
                                      source, payload, sizeof payload);
        assert(!sonicell_performance_write_transfer_receive(&transfer, packet, n));
        assert(transfer.phase == SONICELL_PW_IDLE);

        /* Cancel after source capture but before destination write. */
        assert(sonicell_performance_write_transfer_begin(&transfer, 0x10u, 4u));
        assert(sonicell_performance_write_transfer_poll(&transfer, 20u, packet, sizeof packet) == 17u);
        sonicell_performance_write_transfer_mark_sent(&transfer, 20u);
        n = sonicell_dt1_build(packet, sizeof packet, 0x10u,
                               source, payload, sizeof payload);
        assert(sonicell_performance_write_transfer_receive(&transfer, packet, n));
        assert(transfer.phase == SONICELL_PW_SEND_DESTINATION);
        sonicell_performance_write_transfer_cancel(&transfer);
        assert(sonicell_performance_write_transfer_poll(&transfer, 40u, packet, sizeof packet) == 0u);

        /* A fresh begin after cancellation must reset slot, block and pacing state. */
        assert(sonicell_performance_write_transfer_begin(&transfer, 0x10u, 12u));
        assert(transfer.phase == SONICELL_PW_SEND_SOURCE);
        assert(transfer.slot == 12u && transfer.block_index == 0u);
        assert(transfer.data_length == 0u && transfer.next_send_ms == 0u);
        assert(sonicell_performance_write_transfer_poll(&transfer, 50u, packet, sizeof packet) == 17u);
        sonicell_performance_write_transfer_cancel(&transfer);
        sonicell_performance_write_transfer_cancel(NULL);
    }

    puts("SonicCell Performance WRITE protocol tests passed");
    return 0;
}
