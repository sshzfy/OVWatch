#ifndef __TOUCH_H__
#define __TOUCH_H__

#ifdef __cplusplus
extern "C"
{
#endif

#include "main.h"
#include "sensor_status.h"
#include <stdbool.h>

/* 设备地址 */
#define Device_Addr        0x15

/* chip id */
#define CST816S        0xB4
#define CST816T        0xB5
#define CST816D        0xB6

/* 触摸屏寄存器 */
#define GestureID             0x01 // 手势ID
#define FingerNum             0x02 // 手指数量
#define XposH                 0x03
#define XposL                 0x04
#define YposH                 0x05
#define YposL                 0x06
#define ChipID                0xA7 // 芯片ID
#define SleepMode             0xE5 // 休眠模式
#define MotionMask 			  0xEC // 连续动作配置
#define IrqPluseWidth         0xED // 中断低脉冲宽度
#define NorScanPer 			  0xEE // 正常扫描周期
#define MotionSlAngle         0xEF // 滑动手势判定角度阈值
#define LpAutoWakeTime        0xF4 // 低功耗模式自动校准周期
#define LpScanTH              0xF5 // 低功耗唤醒阈值
#define LpScanWin             0xF6 // 低功耗扫描窗口
#define LpScanFreq            0xF7 // 低功耗扫描频率
#define LpScanIdac            0xF8 // 低功耗扫描电流
#define AutoSleepTime         0xF9 // 自动休眠超时
#define IrqCtl                0xFA // 中断功能控制
#define AutoReset             0xFB // 自动复位控制
#define LongPressTime         0xFC // 长按判定时间
#define IOCtl                 0xFD // IO控制
#define DisAutoSleep          0xFE // 禁止自动休眠

    /* ================ 触摸屏坐标结构体 ================ */
    typedef struct
    {
	    unsigned int X_Pos;
	    unsigned int Y_Pos;
    } CST816_Info_t;

    /* ================ 手势 ID 识别选项 ================ */
    typedef enum
    {
	    NOGESTURE = 0x00,   // 无手势
	    DOWNGLIDE = 0x01,   // 下滑
	    UPGLIDE = 0x02,     // 上滑
	    LEFTGLIDE = 0x03,   // 左滑
	    RIGHTGLIDE = 0x04,  // 右滑
	    CLICK = 0x05,       // 点击
	    DOUBLECLICK = 0x0B, // 双击
	    LONGPRESS = 0x0C,   // 长按
    } GestureID_t;

    /* ================ 连续动作配置选项 ================ */
    typedef enum
    {
    	M_DISABLE = 0x00,   // 禁用连续动作
    	EnDClick = 0x01,    // 启用双击手势
    	EnConUD = 0x02,     // 启用上下滑动手势
    	EnConLR = 0x04,     // 启用左右滑动手势
    	M_ALLENABLE = 0x07, // 启用所有连续动作
    } MotionMask_t;

    /* ================ 中断功能控制选项 ================ */
    typedef enum
    {
    	OnceWLP = 0x01,  // 长按手势只发出一个低脉冲信号。
    	EnMotion = 0x10, // 检测到手势时，发出低脉冲。
    	EnChange = 0x20, // 检测到触摸状态变化时，发出低脉冲。
    	EnTouch = 0x40,  // 检测到触摸时，周期性发出低脉冲。
    	EnTest = 0x80,   // 中断引脚测试，使能后自动周期性发出低脉冲。
    } IrqCtl_t;

    /* ================ 触摸校准 ================ */
    #define TOUCH_CAL_MAX_OFFSET 			  60
    #define TOUCH_CAL_TAP_COUNT 			  5U
    #define TOUCH_CAL_TARGET_HALF_SIZE        48U
    #define TOUCH_CAL_RECORD_ADDR             0x00U
    #define TOUCH_CAL_RECORD_SIZE             16U
    #define TOUCH_CAL_VERSION                 1U

    bool Touch_CalLoad(void);
    void Touch_CalBegin(void);
    void Touch_CalEnd(void);
    uint8_t Touch_CalAddPoint(uint16_t raw_x, uint16_t raw_y);
    bool Touch_CalIsActive(void);


	Sensor_Status_t Touch_Init(void);
	void Touch_Reset(void);
	Sensor_Status_t Touch_Read(CST816_Info_t *touch_info);
	GestureID_t Touch_GetGesture(void);
	uint8_t Touch_GetFingerNum(void);
	uint8_t Touch_ReadRegister(uint8_t register_address);
	Sensor_Status_t Touch_WriteRegister(uint8_t register_address, uint8_t register_value);
	Sensor_Status_t Touch_Sleep(void);
	Sensor_Status_t Touch_Wakeup(void);

#ifdef __cplusplus
}
#endif

#endif /* __TOUCH_H__ */
