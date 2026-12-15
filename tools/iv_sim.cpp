#include "iv_monitor_core.h"

#include <cctype>
#include <cerrno>
#include <cstdint>
#include <cstdio>
#include <cstdlib>
#include <cstring>
#include <fstream>
#include <iostream>
#include <sstream>
#include <string>
#include <vector>

namespace {

struct SimSample {
  uint32_t timeMs;
  uint32_t totalDrops;
  uint32_t flowRateDpm;
  float remainingVolumeMl;
  uint32_t etaMin;
  bool alertActive;
  const char* status;
};

struct CliOptions {
  uint32_t bagVolumeMl = 500U;
  uint32_t dropFactor = 20U;
  uint32_t dropTimeoutMs = 15000U;
  uint32_t durationMs = 135000U;
  uint32_t sampleStepMs = 5U;
  std::string scenario = "occlusion";
  std::string inputPath;
  std::string format = "table";
};

void print_help() {
  std::cout << "iv_sim - Host simulator for Smart IV Drip Monitor core logic\n\n"
            << "Usage:\n"
            << "  iv_sim [options]\n\n"
            << "Options:\n"
            << "  --help                 Show this help message and exit\n"
            << "  --scenario NAME        Built-in profile: steady | occlusion | empty (default: occlusion)\n"
            << "  --input PATH           Load synthetic drop schedule from JSON file\n"
            << "  --bag-ml N             IV bag volume in mL (> 0, default: 500)\n"
            << "  --drop-factor N        Drops per mL (> 0, default: 20)\n"
            << "  --timeout-ms N         No-drop alert timeout in ms (> 0, default: 15000)\n"
            << "  --duration-ms N        Total simulation window in ms (default: 135000)\n"
            << "  --format FMT           Output format: table | json (default: table)\n";
}

bool parse_u32(const char* text, uint32_t& out) {
  if (text == nullptr || *text == '\0' || *text == '-') {
    return false;
  }
  errno = 0;
  char* end = nullptr;
  unsigned long val = std::strtoul(text, &end, 10);
  if (errno != 0 || end == text || *end != '\0' || val > 0xFFFFFFFFUL) {
    return false;
  }
  out = static_cast<uint32_t>(val);
  return true;
}

bool extract_json_u32(const std::string& json, const char* key, uint32_t& out) {
  const std::string needle = std::string("\"") + key + "\"";
  const size_t pos = json.find(needle);
  if (pos == std::string::npos) return false;
  const size_t colon = json.find(':', pos + needle.size());
  if (colon == std::string::npos) return false;
  size_t i = colon + 1;
  while (i < json.size() && std::isspace(static_cast<unsigned char>(json[i]))) ++i;
  if (i >= json.size() || !std::isdigit(static_cast<unsigned char>(json[i]))) return false;
  size_t j = i;
  while (j < json.size() && std::isdigit(static_cast<unsigned char>(json[j]))) ++j;
  return parse_u32(json.substr(i, j - i).c_str(), out);
}

bool extract_json_array_u32(const std::string& json, const char* key, std::vector<uint32_t>& out) {
  const std::string needle = std::string("\"") + key + "\"";
  const size_t pos = json.find(needle);
  if (pos == std::string::npos) return false;
  const size_t lb = json.find('[', pos + needle.size());
  const size_t rb = json.find(']', lb);
  if (lb == std::string::npos || rb == std::string::npos || rb < lb) return false;

  out.clear();
  size_t i = lb + 1;
  while (i < rb) {
    while (i < rb && !std::isdigit(static_cast<unsigned char>(json[i]))) {
      if (json[i] == '-') return false;
      ++i;
    }
    if (i >= rb) break;
    size_t j = i;
    while (j < rb && std::isdigit(static_cast<unsigned char>(json[j]))) ++j;
    uint32_t v = 0;
    if (!parse_u32(json.substr(i, j - i).c_str(), v)) return false;
    out.push_back(v);
    i = j;
  }
  return true;
}

bool load_json_schedule(const std::string& path,
                        CliOptions& opts,
                        std::vector<uint32_t>& drops,
                        std::string& err) {
  std::ifstream in(path, std::ios::binary);
  if (!in.is_open()) {
    err = "unable to open input file: " + path;
    return false;
  }
  std::ostringstream ss;
  ss << in.rdbuf();
  const std::string content = ss.str();

  extract_json_u32(content, "bag_volume_ml", opts.bagVolumeMl);
  extract_json_u32(content, "drop_factor", opts.dropFactor);
  extract_json_u32(content, "drop_timeout_ms", opts.dropTimeoutMs);
  extract_json_u32(content, "duration_ms", opts.durationMs);
  extract_json_u32(content, "sample_step_ms", opts.sampleStepMs);
  if (!extract_json_array_u32(content, "drop_events_ms", drops)) {
    err = "missing or invalid 'drop_events_ms' array in " + path;
    return false;
  }
  return true;
}

std::vector<uint32_t> build_builtin_drops(const CliOptions& opts) {
  std::vector<uint32_t> drops;
  if (opts.scenario == "steady") {
    for (uint32_t t = 2000U; t <= opts.durationMs; t += 2000U) {
      drops.push_back(t);
    }
  } else if (opts.scenario == "occlusion") {
    for (uint32_t t = 2000U; t <= opts.durationMs; t += 2000U) {
      if (t > 80000U && t < 102000U) continue;  // 22s line occlusion triggers timeout alert
      drops.push_back(t);
    }
  } else if (opts.scenario == "empty") {
    for (uint32_t t = 1000U; t <= opts.durationMs; t += 1000U) {
      if (t <= 45000U) drops.push_back(t);
    }
  }
  return drops;
}

bool parse_args(int argc, char** argv, CliOptions& opts, bool& helpShown) {
  helpShown = false;
  for (int i = 1; i < argc; ++i) {
    const std::string arg = argv[i];
    auto need_val = [&](const char* flag) -> const char* {
      if (i + 1 >= argc) {
        std::cerr << "Error: missing value for " << flag << "\n";
        return nullptr;
      }
      return argv[++i];
    };

    if (arg == "--help" || arg == "-h") {
      print_help();
      helpShown = true;
      return true;
    } else if (arg == "--scenario") {
      const char* v = need_val("--scenario");
      if (!v) return false;
      opts.scenario = v;
      if (opts.scenario != "steady" && opts.scenario != "occlusion" && opts.scenario != "empty") {
        std::cerr << "Error: --scenario must be steady, occlusion, or empty\n";
        return false;
      }
    } else if (arg == "--input") {
      const char* v = need_val("--input");
      if (!v) return false;
      opts.inputPath = v;
    } else if (arg == "--bag-ml") {
      const char* v = need_val("--bag-ml");
      if (!v || !parse_u32(v, opts.bagVolumeMl)) {
        std::cerr << "Error: invalid integer for --bag-ml\n";
        return false;
      }
    } else if (arg == "--drop-factor") {
      const char* v = need_val("--drop-factor");
      if (!v || !parse_u32(v, opts.dropFactor)) {
        std::cerr << "Error: invalid integer for --drop-factor\n";
        return false;
      }
    } else if (arg == "--timeout-ms") {
      const char* v = need_val("--timeout-ms");
      if (!v || !parse_u32(v, opts.dropTimeoutMs)) {
        std::cerr << "Error: invalid integer for --timeout-ms\n";
        return false;
      }
    } else if (arg == "--duration-ms") {
      const char* v = need_val("--duration-ms");
      if (!v || !parse_u32(v, opts.durationMs)) {
        std::cerr << "Error: invalid integer for --duration-ms\n";
        return false;
      }
    } else if (arg == "--format") {
      const char* v = need_val("--format");
      if (!v) return false;
      opts.format = v;
      if (opts.format != "table" && opts.format != "json") {
        std::cerr << "Error: --format must be table or json\n";
        return false;
      }
    } else {
      std::cerr << "Error: unknown argument '" << arg << "'\n";
      return false;
    }
  }
  return true;
}

}  // namespace

int main(int argc, char** argv) {
  CliOptions opts;
  bool helpShown = false;
  if (!parse_args(argc, argv, opts, helpShown)) {
    return 2;
  }
  if (helpShown) {
    return 0;
  }

  std::vector<uint32_t> drops;
  if (!opts.inputPath.empty()) {
    std::string err;
    if (!load_json_schedule(opts.inputPath, opts, drops, err)) {
      std::cerr << "Error: " << err << "\n";
      return 2;
    }
  } else {
    drops = build_builtin_drops(opts);
  }

  const IvConfig cfg{
      opts.bagVolumeMl,
      opts.dropFactor,
      opts.dropTimeoutMs,
      5U,
      60000U,
      300U,
  };
  IvMonitorState st{};
  const char* cfgErr = nullptr;
  if (!iv_init(st, cfg, 0U, &cfgErr)) {
    std::cerr << "Error: " << (cfgErr ? cfgErr : "invalid config") << "\n";
    return 2;
  }

  std::vector<SimSample> timeline;
  size_t dropIdx = 0;
  uint32_t alertsTriggered = 0;
  uint32_t restorations = 0;

  for (uint32_t t = 0U; t <= opts.durationMs; t += opts.sampleStepMs) {
    bool irLow = false;
    while (dropIdx < drops.size() && drops[dropIdx] + 20U < t) {
      ++dropIdx;
    }
    if (dropIdx < drops.size() && t >= drops[dropIdx] && t <= drops[dropIdx] + 20U) {
      irLow = true;
    }

    const IvStepResult res = iv_step(st, t, irLow);
    if (res.flowAlertTriggered) ++alertsTriggered;
    if (res.flowRestored) ++restorations;

    if (t % 5000U == 0U || res.flowAlertTriggered || res.flowRestored || res.minuteUpdated) {
      const char* status = st.bagEmpty ? "Bag Empty"
                           : st.alertActive ? "Flow Stopped"
                                            : "Monitoring";
      timeline.push_back(SimSample{
          t,
          st.totalDropCount,
          st.flowRateDpm,
          st.remainingVolumeMl,
          st.timeRemainingMin,
          st.alertActive,
          status,
      });
    }
  }

  if (opts.format == "json") {
    std::cout << "{\n"
              << "  \"config\": {\"bag_volume_ml\": " << opts.bagVolumeMl
              << ", \"drop_factor\": " << opts.dropFactor
              << ", \"drop_timeout_ms\": " << opts.dropTimeoutMs << "},\n"
              << "  \"summary\": {\"total_drops\": " << st.totalDropCount
              << ", \"final_flow_rate_dpm\": " << st.flowRateDpm
              << ", \"remaining_volume_ml\": " << st.remainingVolumeMl
              << ", \"alerts_triggered\": " << alertsTriggered
              << ", \"flow_restorations\": " << restorations << "},\n"
              << "  \"samples\": [\n";
    for (size_t i = 0; i < timeline.size(); ++i) {
      const auto& s = timeline[i];
      std::cout << "    {\"time_ms\": " << s.timeMs
                << ", \"drops\": " << s.totalDrops
                << ", \"flow_rate_dpm\": " << s.flowRateDpm
                << ", \"remaining_volume_ml\": " << s.remainingVolumeMl
                << ", \"eta_min\": " << s.etaMin
                << ", \"alert_active\": " << (s.alertActive ? "true" : "false")
                << ", \"status\": \"" << s.status << "\"}"
                << (i + 1 < timeline.size() ? "," : "") << "\n";
    }
    std::cout << "  ]\n}\n";
  } else {
    std::printf("Smart IV Drip Monitor Simulation | bag=%umL | factor=%udrops/mL | timeout=%ums\n",
                opts.bagVolumeMl, opts.dropFactor, opts.dropTimeoutMs);
    std::printf("%-8s  %-7s  %-9s  %-10s  %-8s  %-13s\n",
                "TIME(s)", "DROPS", "FLOW(dpm)", "REM(mL)", "ETA", "STATUS");
    std::printf("-----------------------------------------------------------------\n");
    for (const auto& s : timeline) {
      char etaStr[24];
      iv_format_duration(s.etaMin, etaStr, sizeof(etaStr));
      std::printf("%-8.1f  %-7u  %-9u  %-10.2f  %-8s  %-13s\n",
                  static_cast<double>(s.timeMs) / 1000.0,
                  s.totalDrops,
                  s.flowRateDpm,
                  static_cast<double>(s.remainingVolumeMl),
                  etaStr,
                  s.status);
    }
    std::printf("-----------------------------------------------------------------\n");
    std::printf("Summary: total_drops=%u, alerts=%u, restorations=%u, remaining=%.2f mL\n",
                st.totalDropCount, alertsTriggered, restorations,
                static_cast<double>(st.remainingVolumeMl));
  }

  return 0;
}
