#pragma once

#include <cstddef>
#include <cstdint>
#include <cstdio>
#include <limits>

/// Calibration and timing parameters for the IV drip monitor.
struct IvConfig {
  uint32_t bagVolumeMl;
  uint32_t dropFactor;
  uint32_t dropTimeoutMs;
  uint32_t debounceMs;
  uint32_t flowWindowMs;
  uint32_t buzzerIntervalMs;
};

/// Live infusion telemetry and edge-detection state.
struct IvMonitorState {
  IvConfig config;
  uint32_t totalDrops;
  uint32_t totalDropCount;
  uint32_t minuteDropCount;
  uint32_t flowRateDpm;
  uint32_t remainingDrops;
  uint32_t timeRemainingMin;
  float remainingVolumeMl;
  uint32_t startTimeMs;
  uint32_t lastDropTimeMs;
  uint32_t lastMinuteTimeMs;
  uint32_t irLowSinceMs;
  uint32_t lastBuzzerToggleMs;
  bool irLowCandidate;
  bool dropDetected;
  bool alertActive;
  bool buzzerState;
  bool bagEmpty;
};

/// Single-tick state transitions emitted by iv_step.
struct IvStepResult {
  bool newDrop;
  bool flowRestored;
  bool flowAlertTriggered;
  bool minuteUpdated;
};

/// Returns the default 500 mL, 20 drops/mL, 15 s timeout configuration.
inline IvConfig iv_default_config() {
  return IvConfig{500U, 20U, 15000U, 5U, 60000U, 300U};
}

/// Validates boundary constraints on infusion configuration.
inline bool iv_validate_config(const IvConfig& cfg, const char** errMsg = nullptr) {
  if (cfg.bagVolumeMl == 0U) {
    if (errMsg) *errMsg = "bagVolumeMl must be greater than 0";
    return false;
  }
  if (cfg.dropFactor == 0U) {
    if (errMsg) *errMsg = "dropFactor must be greater than 0";
    return false;
  }
  if (cfg.dropTimeoutMs == 0U) {
    if (errMsg) *errMsg = "dropTimeoutMs must be greater than 0";
    return false;
  }
  if (cfg.flowWindowMs == 0U) {
    if (errMsg) *errMsg = "flowWindowMs must be greater than 0";
    return false;
  }
  if (cfg.bagVolumeMl > std::numeric_limits<uint32_t>::max() / cfg.dropFactor) {
    if (errMsg) *errMsg = "bagVolumeMl * dropFactor overflows uint32_t";
    return false;
  }
  if (errMsg) *errMsg = nullptr;
  return true;
}

/// Initializes monitor state at start timestamp nowMs. Returns false on invalid config.
inline bool iv_init(IvMonitorState& state,
                    const IvConfig& cfg,
                    uint32_t nowMs,
                    const char** errMsg = nullptr) {
  if (!iv_validate_config(cfg, errMsg)) {
    return false;
  }
  state = IvMonitorState{};
  state.config = cfg;
  state.totalDrops = cfg.bagVolumeMl * cfg.dropFactor;
  state.remainingDrops = state.totalDrops;
  state.remainingVolumeMl = static_cast<float>(cfg.bagVolumeMl);
  state.startTimeMs = nowMs;
  state.lastDropTimeMs = nowMs;
  state.lastMinuteTimeMs = nowMs;
  state.lastBuzzerToggleMs = nowMs;
  return true;
}

/// Advances drop detection, flow rate, ETA, and timeout buzzer state by one sample.
inline IvStepResult iv_step(IvMonitorState& state, uint32_t nowMs, bool irSensorLow) {
  IvStepResult res{};

  if (!state.dropDetected && irSensorLow) {
    if (!state.irLowCandidate) {
      state.irLowCandidate = true;
      state.irLowSinceMs = nowMs;
    }
    if (static_cast<uint32_t>(nowMs - state.irLowSinceMs) >= state.config.debounceMs) {
      state.dropDetected = true;
      state.irLowCandidate = false;
      state.totalDropCount++;
      state.minuteDropCount++;
      state.lastDropTimeMs = nowMs;
      res.newDrop = true;
      if (state.alertActive) {
        state.alertActive = false;
        state.buzzerState = false;
        res.flowRestored = true;
      }
    }
  } else if (!irSensorLow) {
    state.dropDetected = false;
    state.irLowCandidate = false;
  }

  if (static_cast<uint32_t>(nowMs - state.lastMinuteTimeMs) >= state.config.flowWindowMs) {
    state.flowRateDpm = state.minuteDropCount;
    state.minuteDropCount = 0U;
    state.lastMinuteTimeMs = nowMs;
    res.minuteUpdated = true;
  }

  state.remainingDrops =
      (state.totalDropCount >= state.totalDrops) ? 0U : (state.totalDrops - state.totalDropCount);
  state.bagEmpty = (state.remainingDrops == 0U);
  state.remainingVolumeMl =
      static_cast<float>(state.remainingDrops) / static_cast<float>(state.config.dropFactor);

  const uint32_t elapsedMin = static_cast<uint32_t>(nowMs - state.startTimeMs) / 60000U;
  if (elapsedMin > 0U && state.totalDropCount > 0U) {
    const float avgFlowRate =
        static_cast<float>(state.totalDropCount) / static_cast<float>(elapsedMin);
    state.timeRemainingMin =
        (avgFlowRate > 0.0f)
            ? static_cast<uint32_t>(static_cast<float>(state.remainingDrops) / avgFlowRate)
            : 0U;
  } else {
    state.timeRemainingMin = 0U;
  }

  if (!state.alertActive &&
      static_cast<uint32_t>(nowMs - state.lastDropTimeMs) >= state.config.dropTimeoutMs) {
    state.alertActive = true;
    state.buzzerState = true;
    state.lastBuzzerToggleMs = nowMs;
    res.flowAlertTriggered = true;
  } else if (state.alertActive && state.config.buzzerIntervalMs > 0U &&
             static_cast<uint32_t>(nowMs - state.lastBuzzerToggleMs) >=
                 state.config.buzzerIntervalMs) {
    state.buzzerState = !state.buzzerState;
    state.lastBuzzerToggleMs = nowMs;
  }

  return res;
}

/// Formats remaining minutes as "Xh Ym" or "Y min" into a caller-owned buffer.
inline void iv_format_duration(uint32_t minutes, char* out, size_t outSize) {
  if (out == nullptr || outSize == 0U) {
    return;
  }
  const uint32_t hours = minutes / 60U;
  const uint32_t mins = minutes % 60U;
  if (hours > 0U) {
    std::snprintf(out, outSize, "%uh %um", hours, mins);
  } else {
    std::snprintf(out, outSize, "%u min", mins);
  }
}
