#ifndef DIAG_POLICY_H
#define DIAG_POLICY_H

/** 是否允许将诊断输出到控制台（会话门控；与 diag_enable / 级别 AND） */
int diag_policy_console_allowed(void);

#endif
