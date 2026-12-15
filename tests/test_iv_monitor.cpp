#include "iv_monitor_core.h"

#include <cmath>
#include <cstdio>
#include <cstring>
#include <limits>

namespace {

int g_failures = 0;

void expect_true(bool cond, const char* name) {
  if (!cond) {
    std::fprintf(stderr, "FAIL: %s\n", name);
    ++g_failures;
  }
}

void expect_eq_u32(uint32_t actual, uint32_t expected, const char* name) {
  if (actual != expected) {
    std::fprintf(stderr, "FAIL: %s (expected=%u, actual=%u)\n", name, expected, actual);
    ++g_failures;
  }
}

void expect_near(float actual, float expected, float eps, const char* name) {
  if (std::fabs(actual - expected) > eps) {
    std::fprintf(stderr, "FAIL: %s (expected=%.4f, actual=%.4f)\n", name, expected, actual);
    ++g_failures;
  }
}

void test_config_validation_rejects_invalid_boundaries() {
  IvMonitorState st{};
  const char* err = nullptr;

  IvConfig zeroVol{0, 20, 15000, 5, 60000, 300};
  expect_true(!iv_init(st, zeroVol, 0, &err), "rejects zero bag volume");
  expect_true(err != nullptr, "provides error message for zero bag volume");

  IvConfig zeroFactor{500, 0, 15000, 5, 60000, 300};
  expect_true(!iv_init(st, zeroFactor, 0, &err), "rejects zero drop factor");

  IvConfig zeroTimeout{500, 20, 0, 5, 60000, 300};
  expect_true(!iv_init(st, zeroTimeout, 0, &err), "rejects zero drop timeout");

  IvConfig overflowCfg{std::numeric_limits<uint32_t>::max(), 2, 15000, 5, 60000, 300};
  expect_true(!iv_init(st, overflowCfg, 0, &err), "rejects bagVolume * dropFactor overflow");

  IvConfig validCfg = iv_default_config();
  expect_true(iv_init(st, validCfg, 1000, &err), "accepts default 500mL / 20 dpmL config");
  expect_eq_u32(st.totalDrops, 10000U, "default totalDrops equals 10000");
  expect_eq_u32(st.remainingDrops, 10000U, "initial remainingDrops equals 10000");
  expect_near(st.remainingVolumeMl, 500.0f, 0.001f, "initial remainingVolumeMl equals 500.0");
}

void test_debounce_and_single_edge_drop_counting() {
  IvMonitorState st{};
  IvConfig cfg = iv_default_config();
  expect_true(iv_init(st, cfg, 0, nullptr), "init ok");

  // Glitch shorter than 5 ms must not count as a drop.
  auto r1 = iv_step(st, 10, true);
  expect_true(!r1.newDrop, "leading edge does not count immediately");
  auto r2 = iv_step(st, 12, false);
  expect_true(!r2.newDrop, "2ms glitch ignored after returning HIGH");
  expect_eq_u32(st.totalDropCount, 0U, "drop count remains 0 after glitch");

  // Sustained LOW for >= 5 ms counts exactly once while beam remains LOW.
  iv_step(st, 20, true);
  auto r3 = iv_step(st, 25, true);
  expect_true(r3.newDrop, "confirmed drop after 5ms debounce");
  auto r4 = iv_step(st, 30, true);
  expect_true(!r4.newDrop, "holding beam LOW does not double-count");
  expect_eq_u32(st.totalDropCount, 1U, "drop count equals 1");
  expect_eq_u32(st.remainingDrops, 9999U, "remainingDrops decremented to 9999");
  expect_near(st.remainingVolumeMl, 499.95f, 0.001f, "remainingVolumeMl equals 499.95");

  // Returning HIGH arms detector for next drop.
  iv_step(st, 40, false);
  iv_step(st, 100, true);
  auto r5 = iv_step(st, 105, true);
  expect_true(r5.newDrop, "second drop confirmed after HIGH reset");
  expect_eq_u32(st.totalDropCount, 2U, "drop count equals 2");
}

void test_flow_rate_eta_and_remaining_clamp() {
  IvMonitorState st{};
  IvConfig cfg{1, 10, 15000, 0, 60000, 300};  // 1 mL * 10 = 10 total drops, 0ms debounce
  expect_true(iv_init(st, cfg, 0, nullptr), "init ok");

  // Simulate 5 drops inside the first 60s window.
  for (uint32_t i = 1; i <= 5; ++i) {
    uint32_t t = i * 10000U;
    iv_step(st, t, true);
    iv_step(st, t + 100U, false);
  }
  expect_eq_u32(st.totalDropCount, 5U, "5 drops counted");
  expect_eq_u32(st.remainingDrops, 5U, "5 drops remaining");
  expect_near(st.remainingVolumeMl, 0.5f, 0.001f, "0.5 mL remaining");

  // Minute boundary at 60000 ms updates flowRateDpm and ETA (~1 min remaining at 5 dpm).
  auto minRes = iv_step(st, 60000U, false);
  expect_true(minRes.minuteUpdated, "minute window rolls over at 60s");
  expect_eq_u32(st.flowRateDpm, 5U, "flowRateDpm equals 5 drops/min");
  expect_eq_u32(st.timeRemainingMin, 1U, "timeRemainingMin equals 1 min");

  // Over-delivery clamps remainingDrops and volume at 0 without underflow.
  for (uint32_t i = 0; i < 8; ++i) {
    uint32_t t = 61000U + i * 1000U;
    iv_step(st, t, true);
    iv_step(st, t + 100U, false);
  }
  expect_eq_u32(st.totalDropCount, 13U, "totalDropCount tracks 13 drops");
  expect_eq_u32(st.remainingDrops, 0U, "remainingDrops clamps at 0");
  expect_near(st.remainingVolumeMl, 0.0f, 0.001f, "remainingVolumeMl clamps at 0.0");
  expect_true(st.bagEmpty, "bagEmpty flag set when remainingDrops hits 0");
}

void test_flow_timeout_alert_buzzer_and_restore() {
  IvMonitorState st{};
  IvConfig cfg = iv_default_config();
  expect_true(iv_init(st, cfg, 0, nullptr), "init ok");

  // No drops for 15000 ms triggers alert.
  auto beforeTimeout = iv_step(st, 14999U, false);
  expect_true(!beforeTimeout.flowAlertTriggered && !st.alertActive, "no alert before 15000 ms");

  auto atTimeout = iv_step(st, 15000U, false);
  expect_true(atTimeout.flowAlertTriggered, "alert triggered at 15000 ms");
  expect_true(st.alertActive, "alertActive set");
  expect_true(st.buzzerState, "buzzer starts ON at alert trigger");

  // Non-blocking buzzer toggles every 300 ms.
  iv_step(st, 15299U, false);
  expect_true(st.buzzerState, "buzzer still ON at +299 ms");
  iv_step(st, 15300U, false);
  expect_true(!st.buzzerState, "buzzer toggles OFF at +300 ms");
  iv_step(st, 15600U, false);
  expect_true(st.buzzerState, "buzzer toggles ON at +600 ms");

  // New confirmed drop clears alert and signals flowRestored.
  iv_step(st, 16000U, true);
  auto restored = iv_step(st, 16005U, true);
  expect_true(restored.newDrop, "drop detected while in alert");
  expect_true(restored.flowRestored, "flowRestored signaled");
  expect_true(!st.alertActive, "alertActive cleared");
  expect_true(!st.buzzerState, "buzzer silenced on flow restore");
}

void test_millis_wraparound_and_duration_formatting() {
  IvMonitorState st{};
  IvConfig cfg = iv_default_config();
  uint32_t nearWrap = std::numeric_limits<uint32_t>::max() - 5000U;
  expect_true(iv_init(st, cfg, nearWrap, nullptr), "init near uint32 wrap ok");

  // Advance 15000 ms across 32-bit wraparound boundary.
  uint32_t afterWrap = nearWrap + 15000U;
  auto wrapAlert = iv_step(st, afterWrap, false);
  expect_true(wrapAlert.flowAlertTriggered, "timeout fires accurately across millis wraparound");

  char buf[32]{};
  iv_format_duration(0, buf, sizeof(buf));
  expect_true(std::strcmp(buf, "0 min") == 0, "format 0 min");
  iv_format_duration(45, buf, sizeof(buf));
  expect_true(std::strcmp(buf, "45 min") == 0, "format 45 min");
  iv_format_duration(125, buf, sizeof(buf));
  expect_true(std::strcmp(buf, "2h 5m") == 0, "format 125 min as 2h 5m");
}

}  // namespace

int main() {
  test_config_validation_rejects_invalid_boundaries();
  test_debounce_and_single_edge_drop_counting();
  test_flow_rate_eta_and_remaining_clamp();
  test_flow_timeout_alert_buzzer_and_restore();
  test_millis_wraparound_and_duration_formatting();

  if (g_failures == 0) {
    std::printf("ALL 5 TEST SUITES PASSED\n");
    return 0;
  }
  std::fprintf(stderr, "TOTAL FAILURES: %d\n", g_failures);
  return 1;
}
