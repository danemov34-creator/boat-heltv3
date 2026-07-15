#pragma once

#ifndef ARGO_BENCH_ACTUATOR_TEST_ENABLED
#define ARGO_BENCH_ACTUATOR_TEST_ENABLED 1
#endif

constexpr bool kBenchActuatorTestEnabled = ARGO_BENCH_ACTUATOR_TEST_ENABLED != 0;

constexpr uint8_t kBenchMotorDefaultPercent = 5;
constexpr uint8_t kBenchMotorHardMaxPercent = 10;
constexpr uint32_t kBenchMotorMaxDurationMs = 3000;
constexpr uint16_t kBenchRudderTrimPwm = 1500;
constexpr uint16_t kBenchRudderDefaultMinPwm = 1400;
constexpr uint16_t kBenchRudderDefaultMaxPwm = 1600;
constexpr uint16_t kBenchRudderHardMinPwm = 1300;
constexpr uint16_t kBenchRudderHardMaxPwm = 1700;

constexpr const char* kBenchRudderConfirm = "RUDDER_BENCH_NO_HANDS";
constexpr const char* kBenchMotorConfirm = "MOTOR_BENCH_PROP_REMOVED";
