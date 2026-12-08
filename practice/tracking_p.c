/* ============================================================
 * P 控制练习 —— 循迹的核心算法
 * 对应 app/auto_nav.c 的 calc_error() / do_tracking()
 *
 * 约定: 传进来的 s 已经取反过, bit=1 表示"这个传感器在线上"
 *   TRACK_LEFT   = 0x01
 *   TRACK_MIDDLE = 0x02
 *   TRACK_RIGHT  = 0x04
 * ============================================================ */
#include <stdint.h>

#define TRACK_LEFT    0x01
#define TRACK_MIDDLE  0x02
#define TRACK_RIGHT   0x04

/* 循迹参数 (和正式工程一致) */
#define TRACK_BASE_SPEED  45   /* 基础速度 */
#define TRACK_KP          10   /* 比例系数 */
#define TRACK_SPEED_MAX   70   /* 单轮上限 */
#define TRACK_SPEED_MIN   18   /* 单轮下限 (电机启动死区) */

/* 真实工程里由 motor.c 提供 */
extern void motor_set_speed(int left, int right);
extern void motor_brake_all(void);

/* ==================== 你写 ① ==================== */
static int calc_error(uint8_t s)
{
    /* TODO: switch (s) 把 3 位状态映射成误差
     *
     *   TRACK_MIDDLE                  ->  0   正中, 直行
     *   TRACK_LEFT  | TRACK_MIDDLE    -> -1   偏左, 微左转
     *   TRACK_LEFT                    -> -2   极左, 强左转
     *   TRACK_MIDDLE| TRACK_RIGHT     -> +1   偏右, 微右转
     *   TRACK_RIGHT                   -> +2   极右, 强右转
     *   TRACK_LEFT  | TRACK_RIGHT     ->  0   T 字口(左右有线中间没有), 直行
     *   default (全 0)                -> 99   丢线
     */
    return 99;
}

/* ==================== 你写 ② ==================== */
static void do_tracking(uint8_t s, uint8_t *last_s)
{
    /* TODO 1: 算误差
     *   int error = calc_error(s);
     *   if (error == 99) {        // 丢线
     *       motor_brake_all();
     *       return;
     *   }
     *   *last_s = s;              // 记下最近一次有效状态
     */

    /* TODO 2: 差速 (P 控制的核心两行)
     *   int correction = TRACK_KP * error;
     *   int left  = TRACK_BASE_SPEED + correction;
     *   int right = TRACK_BASE_SPEED - correction;
     */

    /* TODO 3: 上限 ±TRACK_SPEED_MAX
     *   if (left > TRACK_SPEED_MAX) left = TRACK_SPEED_MAX;
     *   else if (left < -TRACK_SPEED_MAX) left = -TRACK_SPEED_MAX;
     *   (right 同理)
     */

    /* TODO 4: 下限 ±TRACK_SPEED_MIN —— 注意 0 不要动!
     *   if (left > 0 && left < TRACK_SPEED_MIN) left = TRACK_SPEED_MIN;
     *   else if (left < 0 && left > -TRACK_SPEED_MIN) left = -TRACK_SPEED_MIN;
     *   (right 同理)
     */

    /* TODO 5: motor_set_speed(left, right); */
}

/* ============================================================
 * 自检表 (写完后对着看, 全部对上才算对)
 *
 *   s = 0b010 (中)       error =  0  -> left=45  right=45
 *   s = 0b011 (左+中)    error = -1  -> left=35  right=55
 *   s = 0b001 (左)       error = -2  -> left=25  right=65
 *   s = 0b110 (中+右)    error = +1  -> left=55  right=35
 *   s = 0b100 (右)       error = +2  -> left=65  right=25
 *   s = 0b101 (左+右)    error =  0  -> left=45  right=45
 *   s = 0b000 (全黑)     error = 99  -> 刹车
 *
 * 注意: 正式工程的 do_tracking 还多驱动了两个转向 LED,
 *       这里先省掉, 只练控制算法.
 * ============================================================ */
