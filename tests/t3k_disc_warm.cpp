// The NUZ warm start gives the same bytes as decoding on the caller (disc_image.cpp startWarm; NOTES.md "T3K
// level-start sound gap"). Reads each music track the way the game streams it (a 2048-sector opening read, then
// 1024-sector chunks), with some tracks interleaved, once cold (NUZ_NO_WARM=1) and once warm, and compares every byte.
// Needs the owner's disc image (never in git): skipped (passes) without it.
//   t3k_disc_warm_test [path\to\Tempest 3000.nuz]
#include <cstdint>
#include <cstdio>
#include <cstdlib>
#include <cstring>
#include <vector>

#include "t3k_runtime/disc_image.h"

namespace {

struct Seg { uint32_t first, count, kind; };

std::vector<Seg> Segments(const char* path) {
  std::vector<Seg> out;
  FILE* f = std::fopen(path, "rb");
  if (!f) return out;
  uint8_t h[32];
  if (std::fread(h, 1, 32, f) == 32) {
    uint32_t n;
    std::memcpy(&n, h + 16, 4);
    std::vector<uint8_t> t(size_t(n) * 32);
    if (std::fread(t.data(), 1, t.size(), f) == t.size())
      for (uint32_t i = 0; i < n; i++) {
        Seg s;
        std::memcpy(&s.first, &t[i * 32], 4);
        std::memcpy(&s.count, &t[i * 32 + 4], 4);
        std::memcpy(&s.kind, &t[i * 32 + 8], 4);
        out.push_back(s);
      }
  }
  std::fclose(f);
  return out;
}

// The read plan: (segment, start sector within it, sectors).
struct Read { size_t seg; uint32_t at, n; };

std::vector<std::vector<uint8_t>> Run(const char* path, const std::vector<Seg>& segs, const std::vector<Read>& plan,
                                      bool warm) {
#ifdef _WIN32
  _putenv(warm ? "NUZ_NO_WARM=" : "NUZ_NO_WARM=1");
#else
  if (warm) unsetenv("NUZ_NO_WARM"); else setenv("NUZ_NO_WARM", "1", 1);
#endif
  DiscImage d;
  std::vector<std::vector<uint8_t>> out;
  if (!d.open(path)) return out;
  if (warm) d.waitWarm();
  for (const Read& r : plan) {
    const Seg& s = segs[r.seg];
    const uint32_t n = r.at + r.n > s.count ? (r.at < s.count ? s.count - r.at : 0) : r.n;
    std::vector<uint8_t> b(size_t(n) * 2048);
    d.read(uint64_t(s.first + r.at) * 2048, b.data(), b.size());
    out.push_back(std::move(b));
  }
  return out;
}

}  // namespace

int main(int argc, char** argv) {
  const char* path = argc > 1 ? argv[1] : "../Nuance_067/Tempest 3000.nuz";
  if (!DiscImage::IsNuzFile(path)) {
    std::printf("SKIP: no NUZ disc image at %s\n", path);
    return 0;
  }
  const std::vector<Seg> segs = Segments(path);
  std::vector<size_t> music;
  for (size_t i = 0; i < segs.size(); i++)
    if (segs[i].kind == 1) music.push_back(i);
  if (music.size() < 3) {
    std::printf("FAIL: %zu music tracks\n", music.size());
    return 1;
  }
  // tracks 0, 1, the last: each streamed (opening + 2 chunks); track 1's stream interleaved with track 0's
  const size_t a = music[0], b = music[1], c = music.back();
  const std::vector<Read> plan = {{a, 0, 2048}, {b, 0, 2048}, {a, 2048, 1024}, {b, 2048, 1024}, {a, 3072, 1024},
                                  {c, 0, 2048}, {c, 2048, 1024}, {c, 3072, 1024}, {a, 0, 2048}, {a, 2048, 1024}};
  const auto cold = Run(path, segs, plan, false), warm = Run(path, segs, plan, true);
  if (cold.size() != plan.size() || warm.size() != plan.size()) {
    std::printf("FAIL: could not read the disc\n");
    return 1;
  }
  int bad = 0;
  size_t bytes = 0;
  for (size_t i = 0; i < plan.size(); i++) {
    bytes += cold[i].size();
    if (cold[i] != warm[i]) {
      std::printf("FAIL: read %zu (segment %zu, sector +%u) differs\n", i, plan[i].seg, plan[i].at);
      ++bad;
    }
  }
  if (bad) return 1;
  std::printf("PASS: %zu reads, %.1f MB identical warm and cold (%zu music tracks)\n", plan.size(), bytes / 1048576.0,
              music.size());
  return 0;
}
