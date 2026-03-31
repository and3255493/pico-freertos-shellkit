#ifndef DIAG_SESSION_H
#define DIAG_SESSION_H

/** 登录成功后调用：清空诊断环内积压（策略 D9：清空不回放） */
void diag_session_on_login_success(void);

#endif
