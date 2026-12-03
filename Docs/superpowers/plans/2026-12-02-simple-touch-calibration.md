# Minimal Touch Calibration Implementation Plan

> **For agentic workers:** REQUIRED SUB-SKILL: Use superpowers:executing-plans to implement this plan task-by-task. Steps use checkbox (`- [ ]`) syntax for tracking.

**Goal:** Add a five-tap fixed-offset touch calibration directly inside `touch.c` with a minimal LVGL page.

**Architecture:** `touch.c` owns calibration accumulation, CRC, BL24C02F load/save, and coordinate conversion. `Touch_Read()` returns raw coordinates during calibration and calibrated coordinates otherwise. The UI page only displays a cross, a prompt, and `0 / 5` progress.

**Tech Stack:** C99, STM32F411 HAL, FreeRTOS, LVGL 8.3.11, Keil ARMCC 5.06, host GCC tests.

**Spec:** `Docs/superpowers/specs/2026-12-02-touch-calibration-design.md`

## Global Constraints

- Exactly five clicks are used.
- Only `int16_t offset_x` and `int16_t offset_y` are stored.
- Accepted offset range is `-60..60` on both axes.
- BL24C02F record occupies 16 bytes at `0x00`.
- CRC is CRC-16/CCITT-FALSE.
- Calibration and coordinate conversion stay in `touch.c`.
- The calibration page uses the screen object itself as the click target.
- No separate `touch_calibration.c/.h` module.

---

### Task 1: Calibration in touch.c

**Files:**
- Modify: `BSP/Inc/touch.h`
- Modify: `BSP/Src/touch.c`
- Test: `Tests/TouchCalibration/test_touch_calibration.c`

**Interfaces:**
- `bool Touch_CalibrationLoad(void);`
- `void Touch_CalibrationBegin(void);`
- `void Touch_CalibrationEnd(void);`
- `Touch_CalibrationResult_t Touch_CalibrationAddPoint(uint16_t raw_x, uint16_t raw_y);`
- `uint8_t Touch_CalibrationGetProgress(void);`
- `bool Touch_CalibrationIsActive(void);`
- `void Touch_CalibrationApply(uint16_t raw_x, uint16_t raw_y, uint16_t *x, uint16_t *y);`

- [x] **Step 1: Write failing calibration tests against `touch.c`**
- [x] **Step 2: Verify tests fail because calibration APIs are missing**
- [x] **Step 3: Implement accumulation, offset validation, CRC16, EEPROM load/save, and coordinate conversion in `touch.c`**
- [x] **Step 4: Modify `Touch_Read()` to bypass the offset during calibration and apply it in normal mode**
- [x] **Step 5: Run tests and verify `all touch calibration tests passed`**

### Task 2: Minimal calibration page

**Files:**
- Modify: `User/Src/UI/ui_touch_calibration.c`
- Modify: `User/Inc/UI/ui_touch_calibration.h`

- [x] **Step 1: Replace the ring/dots/full-screen layer with a screen-level click callback**
- [x] **Step 2: Show only title, cross, prompt, and progress text**
- [x] **Step 3: Call `Touch_CalibrationAddPoint()` for each click**
- [x] **Step 4: Display result and return after 700 ms**
- [x] **Step 5: Build with Keil**

### Task 3: Integration cleanup

**Files:**
- Modify: `Task/Src/task_display.c`
- Modify: `Task/Src/task_init.c`
- Modify: `UserLib/Lvgl/porting/lv_port_indev.c`
- Modify: `UI/screens/ui_Config.c`
- Modify: `UI/screens/ui_Config.h`
- Modify: `User/Inc/UI/ui_navigation.h`
- Modify: `User/Src/UI/ui_navigation.c`
- Modify: `UI/ui.c`
- Modify: `UI/ui.h`
- Modify: `MDK-ARM/Project3_OVWatch.uvprojx`
- Delete: `BSP/Inc/touch_calibration.h`
- Delete: `BSP/Src/touch_calibration.c`

- [x] **Step 1: Load calibration through `Touch_CalibrationLoad()`**
- [x] **Step 2: Ignore gestures while calibration is active**
- [x] **Step 3: Remove calibration handling from `lv_port_indev.c`**
- [x] **Step 4: Keep BL24C02F initialization in `TaskInit`**
- [x] **Step 5: Remove the obsolete calibration module from the project**

### Task 4: Final verification

- [x] **Step 1: Run BL24C02F host tests**
- [x] **Step 2: Run touch calibration host tests against `touch.c`**
- [x] **Step 3: Build the Keil target**
- [x] **Step 4: Check the final diff for whitespace and stale references**