/* ============================================================
 * 练习 1 —— ADC 原始值 → 土壤湿度百分比
 * 对应 app/soil_moisture.c 的 soil_moisture_read()
 *
 * 背景: 土壤湿度传感器输出的是 ADC 原始值, 越干电压越高。
 *       实测: 空气 1038, 泡在水里 607。
 *       需要把它换算成 0~100% 的湿度, 并保证永远不越界。
 *
 * 只写纯 C, 不碰 HAL / FreeRTOS, 方便你单独编译自测。
 * ============================================================ */
#include <stdint.h>
#include <stdio.h>

/* 实测校准点 */
#define DRY_AIR_ADC   1038
#define WATER_ADC     607

/* adc_read() 读失败时返回的哨兵值 */
#define ADC_INVALID   0xFFFFFFFFu

/* ==================== 你写 ① ====================
 * 把 adc 换算成湿度百分比, 通过 out_percent 带回结果。
 *
 * 规则:
 *   1) out_percent == NULL            -> 返回 -1, 什么都不写
 *   2) adc == ADC_INVALID             -> 返回 -1, 什么都不写
 *   3) adc >= DRY_AIR_ADC             -> *out_percent = 0    (比空气还干)
 *   4) adc <= WATER_ADC               -> *out_percent = 100  (比水里还湿)
 *   5) 中间区间: 线性插值, 越接近 DRY_AIR_ADC 湿度越低
 *      100 - (adc - WATER_ADC) * 100 / (DRY_AIR_ADC - WATER_ADC)
 *      整数除法, 截断就截断, 不要用浮点
 *   6) 成功返回 0
 *
 * 提示 (怎么想, 不是怎么写):
 *   - 先判空/判哨兵, 再判两端, 最后才算中间, 顺序不能乱:
 *     中间区间的公式里 adc - WATER_ADC 只有在 adc > WATER_ADC 时才是正数。
 *   - 运算顺序会影响结果: 先乘 100 再除, 和先除再乘, 结果不一样。
 *   - 算出来的范围是否一定落在 [0, 100]? 自己推一遍两个端点。
 */
int soil_calc_percent(uint32_t adc, int *out_percent)
{
    /* TODO */
    return -1;
}

/* ==================== 自检 (写完后对着看) ====================
 *  adc      期望返回   期望 *out_percent
 *  1038        0            0
 *  1039        0            0
 *  607         0            100
 *  606         0            100
 *  700         0            79
 *  822         0            51
 *  1000        0            9
 *  ADC_INVALID -1          不变 (调用前先填 -999, 检查是否仍为 -999)
 *  NULL 指针   -1          —
 * ============================================================ */

int main(void)
{
    uint32_t cases[] = { 1038, 1039, 607, 606, 700, 822, 1000, ADC_INVALID };
    int i;

    for (i = 0; i < (int)(sizeof(cases) / sizeof(cases[0])); i++) {
        int pct = -999;
        int ret = soil_calc_percent(cases[i], &pct);
        printf("adc=%lu  ret=%d  percent=%d\n",
               (unsigned long)cases[i], ret, pct);
    }

    {
        int pct = -999;
        int ret = soil_calc_percent(800, NULL);
        printf("adc=800(NULL)  ret=%d  percent=%d\n", ret, pct);
    }
    return 0;
}
