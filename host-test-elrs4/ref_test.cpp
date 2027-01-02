// Host check of ChiplessLRS elrs_link.c against the ExpressLRS 4.x sources (OTA.cpp, crc.cpp, FHSS.cpp,
// stubborn_sender.cpp, stubborn_receiver.cpp).
#include <cstdio>
#include <cstring>
#include <cstdlib>
#include "OTA.h"
#include "FHSS.h"
#include "common.h"
#include "stubborn_sender.h"
#include "stubborn_receiver.h"
#include "telemetry_protocol.h"
extern "C" {
#include "elrs_link.h"
}

static unsigned failures, checks;
#define CHECK(cond, ...) do { checks++; if (!(cond)) { if (failures++ < 20) { printf("FAIL %s:%d: ", __FILE__, __LINE__); printf(__VA_ARGS__); printf("\n"); } } } while (0)

static uint32_t rng_state = 12345;
static uint32_t rnd() { rng_state = rng_state * 1664525u + 1013904223u; return rng_state >> 8; }

static void set_uid() {
    for (int i = 0; i < 6; i++) UID[i] = (uint8_t)rnd();
    OtaUpdateCrcInitFromUid();
}

// One in `loss` packets is lost, none if 0.
static bool lost(unsigned loss) { return loss && rnd() % loss == 0; }

// A message from the transmitter: StubbornSender as tx_main.cpp drives it, received with elrs_uplink.
// The receiver answers one data packet in `apart` with link statistics that carry the confirm bit.
static void uplink_message(const uint8_t *uid, unsigned length, unsigned apart, unsigned loss) {
    static StubbornSender sender; // keeps its confirm bit between messages, as the transmitter does
    static elrs_uplink_t up;
    static bool ready;
    if (!ready) {
        sender.setMaxPackageIndex(ELRS_MSP_MAX_PACKAGES);
        memset(&up, 0, sizeof(up));
        ready = true;
    }
    uint8_t message[ELRS_DATA_UL_BUFFER];
    for (unsigned i = 0; i < length; i++) message[i] = (uint8_t)rnd();
    sender.SetDataToTransmit(message, (uint8_t)length);
    unsigned completions = 0, steps = 0;
    for (; sender.IsActive() && steps < 20000; steps++) {
        const uint8_t nonce = (uint8_t)rnd();
        OTA_Packet_s pkt;
        memset(&pkt, 0, sizeof(pkt));
        pkt.std.type = PACKET_TYPE_DATA;
        pkt.std.data_ul.packageIndex = sender.GetCurrentPayload(pkt.std.data_ul.payload, sizeof(pkt.std.data_ul.payload));
        OtaNonce = nonce;
        OtaGeneratePacketCrc(&pkt);
        uint8_t d[8];
        memcpy(d, &pkt, 8);
        if (!lost(loss)) {
            CHECK(elrs_check(d, uid, nonce), "uplink data crc");
            const unsigned got = elrs_uplink(&up, d);
            if (got) {
                completions++;
                // Whole parts. A message that fits in one part is followed by an empty one.
                const unsigned parts = (length + ELRS4_DATA_UL_BYTES_PER_CALL - 1) / ELRS4_DATA_UL_BYTES_PER_CALL;
                CHECK(got == (parts < 2 ? 2 : parts) * ELRS4_DATA_UL_BYTES_PER_CALL, "uplink length %u for %u", got, length);
                CHECK(!memcmp(up.message, message, length), "uplink message of %u bytes differs", length);
            }
        }
        if (rnd() % apart) continue;
        uint8_t answer[8];
        const uint8_t back = (uint8_t)rnd();
        elrs_link_stats(answer, uid, back, 100, 50, 5, up.confirm);
        if (up.told < 255) up.told++; // as elrs_c3.h counts its answers
        if (lost(loss)) continue;
        OTA_Packet_s rx;
        memcpy(&rx, answer, 8);
        OtaNonce = back;
        CHECK(OtaValidatePacketCrc(&rx), "reference rejects the answer");
        memcpy(&rx, answer, 8);
        sender.ConfirmCurrentPayload(rx.std.data_dl.stubbornAck);
    }
    CHECK(!sender.IsActive(), "uplink of %u bytes not finished, apart %u, loss %u", length, apart, loss);
    CHECK(completions == 1, "uplink of %u bytes completed %u times, apart %u, loss %u", length, completions, apart, loss);
}

// A message to the transmitter: elrs_downlink_* received by StubbornReceiver as tx_main.cpp drives it
// (ProcessOtaDataDl), confirmed with the bit in the stick packets.
static void downlink_message(const uint8_t *uid, unsigned length, unsigned loss) {
    static StubbornReceiver receiver;
    static elrs_downlink_t down;
    static uint8_t buffer[CRSF_MAX_PACKET_LEN];
    static bool ready;
    if (!ready) {
        receiver.setMaxPackageIndex(ELRS4_DATA_DL_MAX_PACKAGES);
        receiver.SetDataToReceive(buffer, sizeof(buffer));
        memset(&down, 0, sizeof(down));
        OtaUpdateSerializers(smWideOr8ch, OTA4_PACKET_SIZE);
        ready = true;
    }
    uint8_t message[64];
    for (unsigned i = 0; i < length; i++) message[i] = (uint8_t)rnd();
    CHECK(elrs_downlink_put(&down, message, length), "downlink busy before a message of %u bytes", length);
    unsigned completions = 0, steps = 0;
    for (; (down.state != elrs_downlink_t::DOWNLINK_IDLE || !completions) && steps < 20000; steps++) {
        // The receiver's turn: the next part, or link statistics once the message is through.
        uint8_t d[8];
        const uint8_t nonce = (uint8_t)rnd();
        if (down.state != elrs_downlink_t::DOWNLINK_IDLE)
            elrs_downlink_part(&down, d, uid, nonce, false);
        else
            elrs_link_stats(d, uid, nonce, 100, 50, 5, false);
        if (!lost(loss)) {
            OTA_Packet_s rx;
            memcpy(&rx, d, 8);
            OtaNonce = nonce;
            CHECK(OtaValidatePacketCrc(&rx), "reference rejects a downlink part");
            memcpy(&rx, d, 8);
            if (rx.std.type == PACKET_TYPE_DATA)
                receiver.ReceiveData(rx.std.data_dl.packageIndex, rx.std.data_dl.payload, sizeof(rx.std.data_dl.payload));
            else
                receiver.ReceiveData(rx.std.data_dl.packageIndex, rx.std.data_dl.ul_link_stats.payload,
                                     sizeof(rx.std.data_dl.ul_link_stats.payload));
            if (receiver.HasFinishedData()) {
                completions++;
                CHECK(!memcmp(buffer, message, length), "downlink message of %u bytes differs", length);
                receiver.Unlock();
            }
        }
        // The transmitter's turn: a few stick packets with its confirm bit.
        for (unsigned k = 1 + rnd() % 3; k; k--) {
            uint32_t channels[16];
            for (unsigned c = 0; c < 16; c++) channels[c] = 172 + rnd() % (1811 - 172 + 1);
            OTA_Packet_s pkt;
            memset(&pkt, 0, sizeof(pkt));
            pkt.std.type = PACKET_TYPE_RCDATA;
            OtaNonce = (uint8_t)rnd();
            OtaPackChannelData(&pkt, channels, receiver.GetCurrentConfirm());
            OtaGeneratePacketCrc(&pkt);
            uint8_t s[8];
            memcpy(s, &pkt, 8);
            if (!lost(loss)) elrs_downlink_heard(&down, s);
        }
    }
    CHECK(down.state == elrs_downlink_t::DOWNLINK_IDLE, "downlink of %u bytes not finished, loss %u", length, loss);
    CHECK(completions == 1, "downlink of %u bytes completed %u times, loss %u", length, completions, loss);
}

int main() {
    static_assert(sizeof(OTA_Packet4_s) == 8, "size");
    for (int round = 0; round < 200; round++) {
        set_uid();
        const uint8_t *uid = UID + 2;

        // Hop sequence and sync channel
        FHSSrandomiseFHSSsequence(OtaGetUidSeed());
        uint8_t seq[ELRS_HOPS];
        elrs_hop_sequence(uid, seq);
        CHECK(FHSSgetSequenceCount() == ELRS_HOPS, "sequence count %u", (unsigned)FHSSgetSequenceCount());
        CHECK(FHSSgetChannelCount() == 80, "channel count");
        bool same = true;
        for (unsigned i = 0; i < ELRS_HOPS; i++) same &= FHSSsequence[i] == seq[i];
        CHECK(same, "hop sequence differs, round %d", round);
        CHECK(FHSSsequence[0] == ELRS_SYNC_CHANNEL, "sync channel %u", FHSSsequence[0]);

        for (int hybrid = 0; hybrid < 2; hybrid++) {
            OtaUpdateSerializers(hybrid ? smHybridOr16ch : smWideOr8ch, OTA4_PACKET_SIZE);
            uint32_t sent[16], got[16];
            for (unsigned nonce = 0; nonce < 256; nonce++) {
                OtaNonce = (uint8_t)nonce;
                for (unsigned c = 0; c < 16; c++) sent[c] = 172 + rnd() % (1811 - 172 + 1);
                sent[4] = rnd() & 1 ? 1792 : 191;
                OTA_Packet_s pkt;
                memset(&pkt, 0, sizeof(pkt));
                pkt.std.type = PACKET_TYPE_RCDATA;
                OtaPackChannelData(&pkt, sent, rnd() & 1);
                OtaGeneratePacketCrc(&pkt);
                uint8_t d[8];
                memcpy(d, &pkt, 8);

                // RC packet CRC
                CHECK(elrs_check(d, uid, (uint8_t)nonce), "rc crc nonce %u", nonce);
                CHECK(!elrs_check(d, uid, (uint8_t)(nonce + 1)), "rc crc accepts wrong nonce");
                CHECK(elrs_find_nonce(d, uid) == (int)nonce, "find nonce %d != %u", elrs_find_nonce(d, uid), nonce);
                uint8_t bad[8];
                memcpy(bad, d, 8);
                bad[1 + rnd() % 6] ^= (uint8_t)(1u << rnd() % 8);
                CHECK(!elrs_check(bad, uid, (uint8_t)nonce), "rc crc accepts a flipped bit");

                // Channels as the ELRS receiver unpacks them
                for (unsigned c = 0; c < 16; c++) got[c] = 0;
                OTA_Packet_s rx;
                memcpy(&rx, d, 8);
                CHECK(OtaValidatePacketCrc(&rx), "reference rejects own packet");
                memcpy(&rx, d, 8);
                OtaUnpackChannelData(&rx, got);
                uint16_t crsf[ELRS_CHANNELS] = {0};
                elrs_channels_crsf(d, (uint8_t)nonce, hybrid, crsf);
                for (unsigned c = 0; c < ELRS_CHANNELS; c++) {
                    if (c >= 5 && !got[c] && !crsf[c]) continue; // not in this packet
                    CHECK(crsf[c] == got[c], "%s nonce %u channel %u: %u, reference %u", hybrid ? "hybrid" : "wide", nonce, c + 1, crsf[c], (unsigned)got[c]);
                }
            }

            // Sync packet, as tx_main.cpp GenerateSyncPacketData fills it
            for (unsigned ratio = 0; ratio < 8; ratio++) {
                for (unsigned model = 0; model < 65; model += 9) {
                    OTA_Packet_s pkt;
                    memset(&pkt, 0, sizeof(pkt));
                    pkt.std.type = PACKET_TYPE_SYNC;
                    pkt.std.sync.fhssIndex = (uint8_t)(rnd() % ELRS_HOPS);
                    pkt.std.sync.nonce = (uint8_t)rnd();
                    pkt.std.sync.rfRateEnum = RATE_LORA_2G4_250HZ;
                    pkt.std.sync.switchEncMode = hybrid;
                    pkt.std.sync.newTlmRatio = ratio;
                    pkt.std.sync.geminiMode = 0;
                    pkt.std.sync.otaProtocol = 0;
                    pkt.std.sync.UID4 = UID[4];
                    pkt.std.sync.UID5 = UID[5];
                    if (model < 64) pkt.std.sync.UID5 ^= (~model) & MODELMATCH_MASK;
                    OtaNonce = pkt.std.sync.nonce;
                    OtaGeneratePacketCrc(&pkt);
                    uint8_t d[8];
                    memcpy(d, &pkt, 8);
                    CHECK(elrs_check(d, uid, 0), "sync crc");
                    CHECK(elrs_check(d, uid, 123), "sync crc must not depend on the nonce");
                    CHECK(elrs_find_nonce(d, uid) == -1, "find nonce on sync");
                    CHECK(elrs_sync_matches(d, uid), "sync uid match, model %u", model);
                    CHECK(d[1] == pkt.std.sync.fhssIndex && d[2] == pkt.std.sync.nonce, "sync index/nonce offsets");
                    unsigned den = 0;
                    bool hy = !hybrid;
                    elrs_sync_settings(d, &den, &hy);
                    const unsigned want = TLMratioEnumToValue((expresslrs_tlm_ratio_e)(ratio + TLM_RATIO_NO_TLM));
                    CHECK(den == want, "tlm denominator %u, reference %u (ratio %u)", den, want, ratio);
                    CHECK(hy == (bool)hybrid, "switch mode");
                    d[5] ^= 1;
                    CHECK(!elrs_sync_matches(d, uid), "sync accepts another UID4");
                }
            }
        }

        // Link statistics downlink, read as tx_main.cpp does
        for (unsigned nonce = 0; nonce < 256; nonce += 7) {
            const unsigned quality = rnd() % 101, weak = 1 + rnd() % 127;
            const int snr = (int)(rnd() % 40) - 20;
            uint8_t d[8];
            const bool confirm = rnd() & 1;
            elrs_link_stats(d, uid, (uint8_t)nonce, quality, weak, snr, confirm);
            OTA_Packet_s rx;
            memcpy(&rx, d, 8);
            OtaNonce = (uint8_t)nonce;
            CHECK(OtaValidatePacketCrc(&rx), "reference rejects link stats, nonce %u", nonce);
            memcpy(&rx, d, 8);
            CHECK(rx.std.type == PACKET_TYPE_LINKSTATS, "link stats type %u", rx.std.type);
            const OTA_LinkStats_s &ls = rx.std.data_dl.ul_link_stats.stats;
            CHECK(rx.std.data_dl.packageIndex == 0 && rx.std.data_dl.stubbornAck == confirm, "link stats header");
            CHECK(ls.uplink_RSSI_1 == weak && ls.uplink_RSSI_2 == weak, "rssi %u/%u want %u", ls.uplink_RSSI_1, ls.uplink_RSSI_2, weak);
            CHECK(ls.lq == quality, "lq %u want %u", ls.lq, quality);
            CHECK(ls.modelMatch == 1 && ls.antenna == 0 && ls.trueDiversityAvailable == 0, "flags");
            CHECK(SNR_DESCALE(ls.SNR) == snr, "snr %d want %d", (int)SNR_DESCALE(ls.SNR), snr);
            OtaNonce = (uint8_t)(nonce + 1);
            memcpy(&rx, d, 8);
            CHECK(!OtaValidatePacketCrc(&rx), "reference accepts link stats with another nonce");
        }
    }
    // Messages in both directions, without and with lost packets
    set_uid();
    const unsigned losses[] = {0, 10, 4};
    for (unsigned l = 0; l < 3; l++)
        for (int round = 0; round < 40; round++) {
            for (unsigned length = 1; length <= 64; length++) uplink_message(UID + 2, length, 1 + rnd() % 8, losses[l]);
            for (unsigned length = 6; length <= 64; length++) downlink_message(UID + 2, length, losses[l]);
        }
    printf("%u checks, %u failures\n", checks, failures);
    return failures != 0;
}
