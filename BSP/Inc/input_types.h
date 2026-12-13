#ifndef __INPUT_TYPES_H__
#define __INPUT_TYPES_H__

#ifdef __cplusplus
extern "C"
{
#endif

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

#ifdef __cplusplus
}
#endif

#endif /* __INPUT_TYPES_H__ */
