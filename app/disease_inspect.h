#ifndef __DISEASE_INSPECT_H
#define __DISEASE_INSPECT_H

#define MAX_INSPECT_RECORDS 16

struct inspect_record {
    int cross_num;
    int class_id;
    int confidence;
    char label[16];
};

int  disease_inspect_init(void);
int  disease_inspect_scan(void);   /* 单次扫描 */
void disease_inspect_start(void);  /* 启动定期巡检 */

int disease_get_class(void);
int disease_get_confidence(void);

/* 巡检记录 */
extern struct inspect_record g_inspect_records[MAX_INSPECT_RECORDS];
extern int g_inspect_record_count;

void disease_record_save(int cross_num, int class_id, int confidence, const char *label);
int  disease_record_count(void);

#endif /* __DISEASE_INSPECT_H */
