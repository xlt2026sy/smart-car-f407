#ifndef __AUTO_NAV_H
#define __AUTO_NAV_H

/* ---- 线色配置 ---- */
/* 传感器低电平有效(LM393开漏+上拉, 白线=0黑底=1), XOR取反后白线=1黑底=0 */
#define NAV_LINE_BLACK        1

/* ---- 比例循迹参数 (P 控制, 白线黑底) ---- */
/*
 * 误差 -2..+2, 左负右正
 *   left  = BASE + KP * error   (error负→left减速)
 *   right = BASE - KP * error   (error负→right加速)
 */
#define TRACK_BASE_SPEED      45   /* 基础速度 */
#define TRACK_KP              10   /* 比例系数: 偏离越大校正越强 */
#define TRACK_SPEED_MAX       70   /* 单轮最大速度 */
#define TRACK_SPEED_MIN       18   /* 单轮最小正转, 低于此值电机不转 */

/* ---- 避障参数 ---- */
#define OBSTACLE_DISTANCE     200  /* 触发避障距离 (mm) */
#define NAV_SCAN_STEPS        5    /* 扫描方向数 (5=左90° 到 右90° 均匀分) */
#define NAV_SCAN_SPEED        25   /* 扫描时旋转速度 */
#define NAV_SCAN_ANGLE_MS     140  /* 每步旋转时间 (ms), 约 20°/步 */

#define NAV_ESCAPE_SPEED      40   /* 逃离速度 */

/* ---- 十字路口参数 ---- */
#define NAV_CROSS_DEBOUNCE    3    /* 连续检测 N 次才确认为十字 */
#define NAV_CROSS_PASS_MS     500  /* 通过十字后持续直行时间 (ms) */
#define NAV_MAX_INSPECT_PTS   8    /* 最大巡检点数量 */

/* ---- 巡检点定义 ---- */
/* 路口编号从 1 开始。设置 inspect_points[] = {2, 4} 表示第2和第4个十字停车拍照 */
extern int g_inspect_points[NAV_MAX_INSPECT_PTS];
extern int g_inspect_point_count;

void auto_nav_thread_entry(void *parameter);

#endif /* __AUTO_NAV_H */
