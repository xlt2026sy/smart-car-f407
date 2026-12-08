/* ============================================================
 * 练习 3 —— 外设状态机: 带超时 + 错误恢复的 ADC 轮询读取
 * 对应 app/adc.c 的 adc_read() / HAL_ADC_PollForConversion()
 *
 * 这里用一个假的结构体模拟 ADC1 的寄存器块, 不碰 HAL:
 *   CR1: bit0 = ADEN (使能), bit2 = START (启动一次转换)
 *   SR : bit1 = EOC  (转换完成), bit4 = OVR (溢出错误)
 *   DR : 转换结果
 *
 * 真实硬件行为(记住, 别在代码里乱写):
 *   - 读 DR 会自动清 EOC   (读清零)
 *   - OVR 需要写 1 清      (写 1 清零)
 *   - 本模拟结构体不会自动清 EOC, 所以本题不检查 EOC 的清除
 * ============================================================ */
#include <stdint.h>
#include <stdio.h>

typedef struct {
    uint32_t CR1;
    uint32_t SR;
    uint32_t DR;
} fake_adc_t;

#define CR1_ADEN   (1u << 0)
#define CR1_START  (1u << 2)
#define SR_EOC     (1u << 1)
#define SR_OVR     (1u << 4)

/* ==================== 你写 ① ====================
 * 启动一次转换并轮询结果。
 *
 * 返回:
 *    0   成功, 结果写进 *out
 *   -1   参数非法 (adc == NULL 或 out == NULL)
 *   -2   外设未使能 (CR1.ADEN == 0)
 *   -3   溢出错误 (SR.OVR == 1)
 *   -4   超时 (轮询 max_polls 次仍没有 EOC)
 *
 * 规则 (顺序本身就是考点):
 *   1) 判参数 -> 判 ADEN, 未使能时 direct return, 一个寄存器都不许写
 *   2) 置 CR1.START 启动转换
 *   3) 最多轮询 max_polls 次; 每次只读一次 SR 存到局部变量,
 *      先判 OVR 再判 EOC
 *   4) OVR 命中: 清 START -> 写 1 清 OVR -> 返回 -3
 *   5) 超时: 清 START -> 返回 -4
 *   6) 成功: 读 DR 写入 *out -> 清 START -> 返回 0
 *
 * 提示:
 *   - max_polls <= 0 时一次都不轮询, 直接按超时处理
 *   - "清 START" 是把 CR1 的 bit2 置 0, 别把整个 CR1 写成 0
 *     (那样会把 ADEN 一起关掉)
 *   - 轮询里不要每次判断都去读 adc->SR, 读一次存局部变量
 */
int adc_poll_read(fake_adc_t *adc, int max_polls, uint32_t *out)
{
    /* TODO */
    return -99;
}

/* ==================== 自检表 (main 会打印出来对照) ====================
 *  场景                      期望 ret  期望 out   期望 CR1.START  SR.OVR
 *  EOC 已就绪, ADEN=1          0        2048          0            0
 *  没有 EOC, max_polls=100    -4         不变          0            0
 *  OVR=1, ADEN=1              -3         不变          0            0(已清)
 *  ADEN=0                     -2         不变          1(未被改)      0
 *  out == NULL                -1         —            -            -
 *  max_polls = 0, EOC=1       -4         不变          0            0
 * ============================================================ */

static void show(const char *name, int ret, uint32_t out,
                 uint32_t cr1, uint32_t sr)
{
    printf("%-28s ret=%-3d out=%-6lu START=%lu OVR=%lu\n",
           name, ret, (unsigned long)out,
           (unsigned long)((cr1 & CR1_START) ? 1 : 0),
           (unsigned long)((sr & SR_OVR) ? 1 : 0));
}

int main(void)
{
    uint32_t out;

    {
        fake_adc_t adc = { CR1_ADEN, SR_EOC, 2048 };
        out = 0;
        int ret = adc_poll_read(&adc, 100, &out);
        show("eoc ready", ret, out, adc.CR1, adc.SR);
    }
    {
        fake_adc_t adc = { CR1_ADEN, 0, 0 };
        out = 777;
        int ret = adc_poll_read(&adc, 100, &out);
        show("timeout", ret, out, adc.CR1, adc.SR);
    }
    {
        fake_adc_t adc = { CR1_ADEN, SR_OVR, 0 };
        out = 777;
        int ret = adc_poll_read(&adc, 100, &out);
        show("overrun", ret, out, adc.CR1, adc.SR);
    }
    {
        fake_adc_t adc = { 0, 0, 0 };
        out = 777;
        int ret = adc_poll_read(&adc, 100, &out);
        show("not enabled", ret, out, adc.CR1, adc.SR);
    }
    {
        out = 777;
        int ret = adc_poll_read(NULL, 100, &out);
        show("null adc", ret, out, 0, 0);
    }
    {
        fake_adc_t adc = { CR1_ADEN, SR_EOC, 1 };
        out = 777;
        int ret = adc_poll_read(&adc, 0, &out);
        show("zero polls", ret, out, adc.CR1, adc.SR);
    }
    return 0;
}
