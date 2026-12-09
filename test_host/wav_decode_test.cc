// Runs the audio bootloader's own QPSK demodulator and packet decoder (as
// braids/bootloader/bootloader.cc drives them) over an update .wav, and
// compares the decoded pages with the .bin. Simulates the ADC: 12-bit
// samples around mid-scale at a given amplitude and polarity.
//   g++ -O2 -I. test_host/wav_decode_test.cc stm_audio_bootloader/qpsk/demodulator.cc
//       stm_audio_bootloader/qpsk/packet_decoder.cc -o test_host/wav_decode_test
//   test_host/wav_decode_test <file.wav> <file.bin> [amplitude] [invert]
#include <cstdio>
#include <cstdlib>
#include <cstring>
#include <vector>

#include "stm_audio_bootloader/qpsk/demodulator.h"
#include "stm_audio_bootloader/qpsk/packet_decoder.h"

using namespace stm_audio_bootloader;

const uint16_t kPageSize = 1024;  // STM32F103 medium density

int main(int argc, char** argv) {
  if (argc < 3) return 2;
  FILE* f = fopen(argv[1], "rb");
  std::vector<uint8_t> wav;
  int c;
  while ((c = fgetc(f)) != EOF) wav.push_back(c);
  fclose(f);
  f = fopen(argv[2], "rb");
  std::vector<uint8_t> bin;
  while ((c = fgetc(f)) != EOF) bin.push_back(c);
  fclose(f);
  double amplitude = argc > 3 ? atof(argv[3]) : 1000.0;
  bool invert = argc > 4 && atoi(argv[4]);

  size_t data = 44;  // canonical header (checked by the size below)
  size_t n = (wav.size() - data) / 2;
  Demodulator demodulator;
  PacketDecoder decoder;
  decoder.Init();
  demodulator.Init(6000.0 / 48000.0 * 4294967296.0, 48000.0 / 6000.0,
                   2.0 * 48000.0 / 12000.0);
  demodulator.SyncCarrier(true);
  decoder.Reset();

  std::vector<uint8_t> out;
  uint8_t page[kPageSize];
  uint16_t packet_index = 0;
  int errors = 0;
  bool done = false;
  for (size_t s = 0; s < n && !done; ++s) {
    int16_t v = wav[data + 2 * s] | (wav[data + 2 * s + 1] << 8);
    double x = v / 32768.0 * amplitude * (invert ? -1 : 1);
    int sample = 2048 + (int)x;
    if (sample < 0) sample = 0;
    if (sample > 4095) sample = 4095;
    demodulator.PushSample(sample);
    demodulator.ProcessAtLeast(1);
    while (demodulator.available() && !done) {
      uint8_t symbol = demodulator.NextSymbol();
      PacketDecoderState state = decoder.ProcessSymbol(symbol);
      if (state == PACKET_DECODER_STATE_OK) {
        memcpy(page + (packet_index % (kPageSize / kPacketSize)) * kPacketSize,
               decoder.packet_data(), kPacketSize);
        ++packet_index;
        if ((packet_index % (kPageSize / kPacketSize)) == 0) {
          out.insert(out.end(), page, page + kPageSize);
          decoder.Reset();
          demodulator.SyncCarrier(false);
        } else {
          decoder.Reset();
          demodulator.SyncDecision();
        }
      } else if (state == PACKET_DECODER_STATE_ERROR_SYNC ||
                 state == PACKET_DECODER_STATE_ERROR_CRC) {
        printf("%s at %.2f s after %d packets\n",
               state == PACKET_DECODER_STATE_ERROR_SYNC ? "@SYN" : "@CRC",
               s / 48000.0, packet_index);
        ++errors;
        done = true;
      } else if (state == PACKET_DECODER_STATE_END_OF_TRANSMISSION) {
        printf("end of transmission at %.2f s\n", s / 48000.0);
        done = true;
      }
    }
  }
  bool same = out.size() >= bin.size() &&
      memcmp(&out[0], &bin[0], bin.size()) == 0;
  printf("decoded %u bytes in %u packets; bin %u bytes; %s\n",
         (unsigned)out.size(), packet_index, (unsigned)bin.size(),
         same ? "MATCHES the .bin" : "DOES NOT match");
  return same && !errors ? 0 : 1;
}
