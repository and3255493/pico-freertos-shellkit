/**
 * 账户文件：/auth_users.txt
 * 每行（第二段为密码类型）：
 *   username|nopass                    无密码
 *   username|sha256:<64位小写hex>      有密码（SHA256）
 * 兼容旧格式：username| 空、username|<64hex>（无 sha256: 前缀）
 * 无文件 / 未 fs_format / 无此文件：等价于仅 SHELL_DEFAULT_USER（root）且无密码
 */
#include "shell_auth.h"

#include "diag_session.h"
#include "shell_cfg_user.h"

#include "app_lfs.h"
#include "out_shell.h"

#include "pico/error.h"
#include "pico/sha256.h"
#include "pico/time.h"

#include "FreeRTOS.h"
#include "semphr.h"

#include <ctype.h>
#include <stdio.h>
#include <string.h>

#ifndef SHELL_AUTH_USERS_PATH
#define SHELL_AUTH_USERS_PATH "/auth_users.txt"
#endif

#ifndef SHELL_AUTH_FILE_NOPASS_TOKEN
#define SHELL_AUTH_FILE_NOPASS_TOKEN "nopass"
#endif
#ifndef SHELL_AUTH_FILE_SHA256_PREFIX
#define SHELL_AUTH_FILE_SHA256_PREFIX "sha256:"
#endif

char shell_auth_slot_names[SHELL_AUTH_SLOT_COUNT][SHELL_AUTH_NAME_MAX] = {
    [0] = SHELL_DEFAULT_USER,
};

typedef struct {
    char name[SHELL_AUTH_NAME_MAX];
    char hash_hex[68];
} shell_auth_rec_t;

static shell_auth_rec_t s_rec[SHELL_AUTH_SLOT_COUNT];
static int s_nusers;
static SemaphoreHandle_t s_auth_mtx;

static void trim_inplace(char *s)
{
    char *p = s;
    while (*p == ' ' || *p == '\t') {
        p++;
    }
    if (p != s) {
        memmove(s, p, strlen(p) + 1u);
    }
    size_t n = strlen(s);
    while (n > 0 && (s[n - 1] == ' ' || s[n - 1] == '\t' || s[n - 1] == '\r' || s[n - 1] == '\n')) {
        s[--n] = '\0';
    }
}

static int auth_str_eq_ci(const char *a, const char *b)
{
    if (a == NULL || b == NULL) {
        return 0;
    }
    while (*a != '\0' && *b != '\0') {
        if (tolower((unsigned char)*a) != tolower((unsigned char)*b)) {
            return 0;
        }
        a++;
        b++;
    }
    return *a == '\0' && *b == '\0';
}

static int hexval(int c)
{
    if (c >= '0' && c <= '9') {
        return c - '0';
    }
    if (c >= 'a' && c <= 'f') {
        return c - 'a' + 10;
    }
    if (c >= 'A' && c <= 'F') {
        return c - 'A' + 10;
    }
    return -1;
}

static int copy_hex64_lowercase(const char *src, char *out65)
{
    if (strlen(src) != 64u) {
        return -1;
    }
    for (size_t i = 0; i < 64u; i++) {
        if (hexval((unsigned char)src[i]) < 0) {
            return -1;
        }
        out65[i] = (char)tolower((unsigned char)src[i]);
    }
    out65[64] = '\0';
    return 0;
}

/** @return 0 无密码，1 有密码并已写入 rec->hash_hex，-1 非法 */
static int parse_secret_field(const char *field, shell_auth_rec_t *rec)
{
    if (field == NULL) {
        return -1;
    }
    if (field[0] == '\0') {
        rec->hash_hex[0] = '\0';
        return 0;
    }
    if (auth_str_eq_ci(field, SHELL_AUTH_FILE_NOPASS_TOKEN)) {
        rec->hash_hex[0] = '\0';
        return 0;
    }
    const char *pfx = SHELL_AUTH_FILE_SHA256_PREFIX;
    size_t plen = strlen(pfx);
    if (strncmp(field, pfx, plen) == 0) {
        if (copy_hex64_lowercase(field + plen, rec->hash_hex) != 0) {
            return -1;
        }
        return 1;
    }
    if (strlen(field) == 64u) {
        if (copy_hex64_lowercase(field, rec->hash_hex) != 0) {
            return -1;
        }
        return 1;
    }
    return -1;
}

static int username_valid(const char *n)
{
    if (n == NULL || n[0] == '\0') {
        return 0;
    }
    size_t len = strlen(n);
    if (len >= SHELL_AUTH_NAME_MAX) {
        return 0;
    }
    for (size_t i = 0; i < len; i++) {
        unsigned char c = (unsigned char)n[i];
        if (!(isalnum(c) || c == '_')) {
            return 0;
        }
    }
    return 1;
}

static int sha256_hex_of_password(const char *plain, size_t plain_len, char *out65)
{
    pico_sha256_state_t st;
    sha256_result_t r;
    if (pico_sha256_start_blocking(&st, SHA256_BIG_ENDIAN, false) != PICO_OK) {
        return -1;
    }
    if (plain_len > 0u) {
        pico_sha256_update_blocking(&st, (const uint8_t *)plain, plain_len);
    }
    pico_sha256_finish(&st, &r);
    for (int i = 0; i < SHA256_RESULT_BYTES; i++) {
        (void)snprintf(out65 + (size_t)i * 2u, 3u, "%02x", r.bytes[i]);
    }
    out65[64] = '\0';
    return 0;
}

static int hash_hex_equal_ci(const char *a, const char *b)
{
    if (strlen(a) != 64u || strlen(b) != 64u) {
        return 0;
    }
    for (int i = 0; i < 64; i++) {
        int ca = hexval((unsigned char)a[i]);
        int cb = hexval((unsigned char)b[i]);
        if (ca < 0 || cb < 0) {
            return 0;
        }
        if (ca != cb) {
            return 0;
        }
    }
    return 1;
}

static const shell_auth_rec_t *find_rec(const char *name)
{
    for (int i = 0; i < s_nusers; i++) {
        if (strcmp(s_rec[i].name, name) == 0) {
            return &s_rec[i];
        }
    }
    return NULL;
}

typedef enum {
    SHELL_AUTH_LOGIN_BOOT = 0,
    SHELL_AUTH_LOGIN_USER = 1,
    SHELL_AUTH_LOGIN_PASS = 2,
    SHELL_AUTH_LOGIN_DONE = 3,
} shell_auth_login_phase_t;

static shell_auth_login_phase_t s_login_phase = SHELL_AUTH_LOGIN_BOOT;
static char s_pending_user[SHELL_AUTH_NAME_MAX];
static ShellCommand *s_pending_cmd;

static char s_prelogin_uname[] = "login";
static ShellCommand s_prelogin_cmd = {
    .attr.value = SHELL_CMD_PERMISSION(0) | SHELL_CMD_TYPE(SHELL_TYPE_USER),
    .data.user.name = s_prelogin_uname,
    .data.user.password = "",
    .data.user.desc = "prelogin",
};

static void ssh_login_arm(Shell *shell)
{
    s_pending_user[0] = '\0';
    s_pending_cmd = NULL;
    s_login_phase = SHELL_AUTH_LOGIN_USER;
    shell->info.user = &s_prelogin_cmd;
    shell->status.isChecked = 0;
}

void shell_auth_shell_boot_init(Shell *shell)
{
    s_login_phase = SHELL_AUTH_LOGIN_BOOT;
    shell->info.user = &s_prelogin_cmd;
    shell->status.isChecked = 0;
}

int shell_auth_login_username_visible(void)
{
    return (s_login_phase == SHELL_AUTH_LOGIN_USER) ? 1 : 0;
}

int shell_auth_ssh_waiting(void)
{
    return (s_login_phase == SHELL_AUTH_LOGIN_USER || s_login_phase == SHELL_AUTH_LOGIN_PASS) ? 1 : 0;
}

int shell_auth_diag_console_allowed(void)
{
    return (s_login_phase == SHELL_AUTH_LOGIN_DONE) ? 1 : 0;
}

void shell_auth_login_or_password_line(Shell *shell)
{
    char *buf = shell->parser.buffer;

    if (s_auth_mtx == NULL) {
        s_auth_mtx = xSemaphoreCreateMutex();
    }
    (void)xSemaphoreTake(s_auth_mtx, portMAX_DELAY);

    if (s_login_phase == SHELL_AUTH_LOGIN_BOOT) {
        (void)xSemaphoreGive(s_auth_mtx);
        shell->parser.length = 0;
        shell->parser.cursor = 0;
        return;
    }

    trim_inplace(buf);

    if (s_login_phase == SHELL_AUTH_LOGIN_USER) {
        if (buf[0] == '\0') {
            shellWriteString(shell, "\r\nLogin incorrect\r\n");
            goto done;
        }
        if (!username_valid(buf) || find_rec(buf) == NULL) {
            shellWriteString(shell, "\r\nLogin incorrect\r\n");
            goto done;
        }
        (void)strncpy(s_pending_user, buf, sizeof(s_pending_user) - 1u);
        s_pending_user[sizeof(s_pending_user) - 1u] = '\0';
        ShellCommand *base = (ShellCommand *)shell->commandList.base;
        s_pending_cmd = shellSeekCommand(shell, s_pending_user, base, 0);
        if (s_pending_cmd == NULL || s_pending_cmd->attr.attrs.type != SHELL_TYPE_USER) {
            shellWriteString(shell, "\r\nLogin incorrect\r\n");
            s_pending_user[0] = '\0';
            s_pending_cmd = NULL;
            goto done;
        }
        if (!shell_auth_user_requires_password(s_pending_user)) {
            shell->info.user = s_pending_cmd;
            shell->status.isChecked = 1;
            s_login_phase = SHELL_AUTH_LOGIN_DONE;
            diag_session_on_login_success();
        } else {
            s_login_phase = SHELL_AUTH_LOGIN_PASS;
            shell->info.user = s_pending_cmd;
        }
        goto done;
    }

    if (s_login_phase == SHELL_AUTH_LOGIN_PASS) {
        if (shell_auth_verify_password_line(s_pending_user, buf)) {
            shell->info.user = s_pending_cmd;
            shell->status.isChecked = 1;
            s_login_phase = SHELL_AUTH_LOGIN_DONE;
            diag_session_on_login_success();
        } else {
            shellWriteString(shell, "\r\npassword error\r\n");
        }
        goto done;
    }

done:
    (void)xSemaphoreGive(s_auth_mtx);
    shell->parser.length = 0;
    shell->parser.cursor = 0;
}

int shell_auth_user_requires_password(const char *username)
{
    const shell_auth_rec_t *r = find_rec(username);
    if (r == NULL) {
        return 0;
    }
    return (r->hash_hex[0] != '\0') ? 1 : 0;
}

int shell_auth_verify_password_line(const char *username, const char *plain)
{
    const shell_auth_rec_t *r = find_rec(username);
    if (r == NULL) {
        return 0;
    }
    if (r->hash_hex[0] == '\0') {
        return (plain == NULL || plain[0] == '\0') ? 1 : 0;
    }
    char calc[68];
    const char *pw = plain ? plain : "";
    if (sha256_hex_of_password(pw, strlen(pw), calc) != 0) {
        return 0;
    }
    return hash_hex_equal_ci(calc, r->hash_hex);
}

void shell_auth_set_user_hook(Shell *shell, const ShellCommand *user)
{
    shell->info.user = user;
    const char *name = user->data.user.name;
    if (name == NULL || name[0] == '\0') {
        shell->status.isChecked = 0;
        return;
    }
    if (!shell_auth_user_requires_password(name)) {
        shell->status.isChecked = 1;
        return;
    }
    if (shell->parser.paramCount >= 2 && shell->parser.param[1] != NULL) {
        shell->status.isChecked = shell_auth_verify_password_line(name, shell->parser.param[1]) ? 1 : 0;
    } else {
        shell->status.isChecked = 0;
    }
}

static void apply_slots_to_names(void)
{
    for (unsigned u = 0; u < SHELL_AUTH_SLOT_COUNT; u++) {
        shell_auth_slot_names[u][0] = '\0';
    }

    /* Keep root in slot 0 so command permission masks can rely on it. */
    int out = 0;
    const shell_auth_rec_t *root = find_rec(SHELL_DEFAULT_USER);
    if (root != NULL && out < (int)SHELL_AUTH_SLOT_COUNT) {
        (void)strncpy(shell_auth_slot_names[out], root->name, SHELL_AUTH_NAME_MAX - 1u);
        shell_auth_slot_names[out][SHELL_AUTH_NAME_MAX - 1u] = '\0';
        out++;
    }
    for (int i = 0; i < s_nusers && out < (int)SHELL_AUTH_SLOT_COUNT; i++) {
        if (strcmp(s_rec[i].name, SHELL_DEFAULT_USER) == 0) {
            continue;
        }
        (void)strncpy(shell_auth_slot_names[out], s_rec[i].name, SHELL_AUTH_NAME_MAX - 1u);
        shell_auth_slot_names[out][SHELL_AUTH_NAME_MAX - 1u] = '\0';
        out++;
    }
}

static void default_bootstrap_user_only(void)
{
    s_nusers = 1;
    (void)strncpy(s_rec[0].name, SHELL_DEFAULT_USER, sizeof(s_rec[0].name) - 1u);
    s_rec[0].name[sizeof(s_rec[0].name) - 1u] = '\0';
    s_rec[0].hash_hex[0] = '\0';
}

/**
 * 非空文件里若只有其它用户、没有 SHELL_DEFAULT_USER，则内存中补一行无密码默认账户；
 * 文件中已有同名则以文件为准。
 */
static void ensure_default_user_in_memory_list(void)
{
    if (find_rec(SHELL_DEFAULT_USER) != NULL) {
        return;
    }
    if (s_nusers >= (int)SHELL_AUTH_SLOT_COUNT) {
        return;
    }
    (void)strncpy(s_rec[s_nusers].name, SHELL_DEFAULT_USER, sizeof(s_rec[s_nusers].name) - 1u);
    s_rec[s_nusers].name[sizeof(s_rec[s_nusers].name) - 1u] = '\0';
    s_rec[s_nusers].hash_hex[0] = '\0';
    s_nusers++;
}

static int parse_and_load(const char *buf, size_t len)
{
    s_nusers = 0;
    const char *p = buf;
    const char *end = buf + len;

    while (p < end && s_nusers < (int)SHELL_AUTH_SLOT_COUNT) {
        while (p < end && (*p == '\r' || *p == '\n')) {
            p++;
        }
        if (p >= end) {
            break;
        }
        const char *line = p;
        while (p < end && *p != '\n' && *p != '\r') {
            p++;
        }
        size_t linelen = (size_t)(p - line);
        if (linelen >= 256u) {
            continue;
        }
        char tmp[256];
        memcpy(tmp, line, linelen);
        tmp[linelen] = '\0';

        char *sep = strchr(tmp, '|');
        if (sep == NULL) {
            continue;
        }
        *sep = '\0';
        char *uname = tmp;
        char *hashp = sep + 1;
        trim_inplace(uname);
        trim_inplace(hashp);
        if (!username_valid(uname)) {
            continue;
        }
        (void)strncpy(s_rec[s_nusers].name, uname, sizeof(s_rec[s_nusers].name) - 1u);
        s_rec[s_nusers].name[sizeof(s_rec[s_nusers].name) - 1u] = '\0';
        if (parse_secret_field(hashp, &s_rec[s_nusers]) < 0) {
            continue;
        }
        s_nusers++;
    }

    if (s_nusers == 0) {
        default_bootstrap_user_only();
    }
    return 0;
}

static int write_users_file(void)
{
    char out[2048];
    size_t o = 0;
    for (int i = 0; i < s_nusers; i++) {
        int n;
        if (s_rec[i].hash_hex[0] == '\0') {
            n = snprintf(out + o, sizeof(out) - o, "%s|%s\r\n", s_rec[i].name, SHELL_AUTH_FILE_NOPASS_TOKEN);
        } else {
            n = snprintf(out + o, sizeof(out) - o, "%s|%s%s\r\n", s_rec[i].name, SHELL_AUTH_FILE_SHA256_PREFIX,
                         s_rec[i].hash_hex);
        }
        if (n <= 0 || (size_t)n >= sizeof(out) - o) {
            return -1;
        }
        o += (size_t)n;
    }
    return app_lfs_file_write(SHELL_AUTH_USERS_PATH, out, o);
}

int shell_auth_sync_from_fs(Shell *shell)
{
    if (shell == NULL) {
        return -1;
    }
    if (!app_lfs_mounted()) {
        default_bootstrap_user_only();
        ensure_default_user_in_memory_list();
        apply_slots_to_names();
        ssh_login_arm(shell);
        return -1;
    }

    if (s_auth_mtx == NULL) {
        s_auth_mtx = xSemaphoreCreateMutex();
    }
    (void)xSemaphoreTake(s_auth_mtx, portMAX_DELAY);

    static char filebuf[2048];
    size_t got = 0;
    int rr = app_lfs_file_read(SHELL_AUTH_USERS_PATH, filebuf, sizeof(filebuf) - 1u, &got);
    if (rr != 0) {
        default_bootstrap_user_only();
    } else {
        filebuf[got] = '\0';
        if (got == 0) {
            default_bootstrap_user_only();
        } else {
            (void)parse_and_load(filebuf, got);
        }
    }

    ensure_default_user_in_memory_list();
    apply_slots_to_names();
    ssh_login_arm(shell);

    (void)xSemaphoreGive(s_auth_mtx);
    return 0;
}

static int upsert_user(const char *name, const char *plain_pw_or_null)
{
    if (!username_valid(name)) {
        return -1;
    }
    char newhash[68];
    newhash[0] = '\0';
    if (plain_pw_or_null != NULL && plain_pw_or_null[0] != '\0') {
        if (sha256_hex_of_password(plain_pw_or_null, strlen(plain_pw_or_null), newhash) != 0) {
            return -2;
        }
    }

    int idx = -1;
    for (int i = 0; i < s_nusers; i++) {
        if (strcmp(s_rec[i].name, name) == 0) {
            idx = i;
            break;
        }
    }
    if (idx < 0) {
        if (s_nusers >= (int)SHELL_AUTH_SLOT_COUNT) {
            return -3;
        }
        idx = s_nusers++;
        (void)strncpy(s_rec[idx].name, name, sizeof(s_rec[idx].name) - 1u);
        s_rec[idx].name[sizeof(s_rec[idx].name) - 1u] = '\0';
    }
    if (newhash[0] == '\0') {
        s_rec[idx].hash_hex[0] = '\0';
    } else {
        memcpy(s_rec[idx].hash_hex, newhash, 65u);
    }
    return write_users_file();
}

static int delete_user(const char *name)
{
    int idx = -1;
    for (int i = 0; i < s_nusers; i++) {
        if (strcmp(s_rec[i].name, name) == 0) {
            idx = i;
            break;
        }
    }
    if (idx < 0) {
        return -1;
    }
    for (int j = idx; j < s_nusers - 1; j++) {
        s_rec[j] = s_rec[j + 1];
    }
    s_nusers--;
    memset(&s_rec[s_nusers], 0, sizeof(s_rec[s_nusers]));
    if (s_nusers == 0) {
        default_bootstrap_user_only();
    }
    return write_users_file();
}

int shell_cmd_user_add(int argc, char *argv[])
{
    if (argc < 2 || argv[1][0] == '\0') {
        out_shell_printf("usage: user_add <name> [password]  (omit password => nopass)\r\n");
        return -1;
    }
    if (!app_lfs_mounted()) {
        out_shell_printf("littlefs not mounted\r\n");
        return -1;
    }
    const char *pw = (argc >= 3) ? argv[2] : NULL;
    if (s_auth_mtx == NULL) {
        s_auth_mtx = xSemaphoreCreateMutex();
    }
    (void)xSemaphoreTake(s_auth_mtx, portMAX_DELAY);

    static char filebuf[2048];
    size_t got = 0;
    int rr = app_lfs_file_read(SHELL_AUTH_USERS_PATH, filebuf, sizeof(filebuf) - 1u, &got);
    if (rr != 0 || got == 0) {
        default_bootstrap_user_only();
    } else {
        filebuf[got] = '\0';
        (void)parse_and_load(filebuf, got);
    }

    int e = upsert_user(argv[1], pw);
    if (e == -3) {
        out_shell_printf("user_add: user table full (max %u)\r\n", (unsigned)SHELL_AUTH_SLOT_COUNT);
        (void)xSemaphoreGive(s_auth_mtx);
        return -1;
    }
    if (e != 0) {
        out_shell_printf("user_add: failed %d\r\n", e);
        (void)xSemaphoreGive(s_auth_mtx);
        return -1;
    }
    apply_slots_to_names();
    out_shell_printf("user_add: ok (%s)\r\n", argv[1]);
    (void)xSemaphoreGive(s_auth_mtx);
    return 0;
}

int shell_cmd_user_del(int argc, char *argv[])
{
    if (argc < 2 || argv[1][0] == '\0') {
        out_shell_printf("usage: user_del <name>\r\n");
        return -1;
    }
    if (!app_lfs_mounted()) {
        out_shell_printf("littlefs not mounted\r\n");
        return -1;
    }
    if (s_auth_mtx == NULL) {
        s_auth_mtx = xSemaphoreCreateMutex();
    }
    (void)xSemaphoreTake(s_auth_mtx, portMAX_DELAY);
    static char filebuf[2048];
    size_t got = 0;
    int rr = app_lfs_file_read(SHELL_AUTH_USERS_PATH, filebuf, sizeof(filebuf) - 1u, &got);
    if (rr == 0 && got > 0) {
        filebuf[got] = '\0';
        (void)parse_and_load(filebuf, got);
    } else {
        default_bootstrap_user_only();
    }

    int e = delete_user(argv[1]);
    if (e != 0) {
        out_shell_printf("user_del: user not found\r\n");
        (void)xSemaphoreGive(s_auth_mtx);
        return -1;
    }
    apply_slots_to_names();
    out_shell_printf("user_del: ok\r\n");
    (void)xSemaphoreGive(s_auth_mtx);
    return 0;
}

int shell_cmd_acct_list(int argc, char *argv[])
{
    (void)argc;
    (void)argv;
    if (!app_lfs_mounted()) {
        out_shell_printf("littlefs not mounted\r\n");
        return -1;
    }
    if (s_auth_mtx == NULL) {
        s_auth_mtx = xSemaphoreCreateMutex();
    }
    (void)xSemaphoreTake(s_auth_mtx, portMAX_DELAY);
    static char filebuf[2048];
    size_t got = 0;
    int rr = app_lfs_file_read(SHELL_AUTH_USERS_PATH, filebuf, sizeof(filebuf) - 1u, &got);
    if (rr == 0 && got > 0) {
        filebuf[got] = '\0';
        (void)parse_and_load(filebuf, got);
    } else {
        default_bootstrap_user_only();
    }

    out_shell_printf("acct_list (file " SHELL_AUTH_USERS_PATH "):\r\n");
    for (int i = 0; i < s_nusers; i++) {
        out_shell_printf("  %-20s  %s\r\n", s_rec[i].name,
                         (s_rec[i].hash_hex[0] != '\0') ? "有密码(sha256)" : "无密码(nopass)");
    }
    (void)xSemaphoreGive(s_auth_mtx);
    return 0;
}

static void print_perm_bits(uint8_t perm)
{
    for (int i = 7; i >= 0; i--) {
        char c = (perm & (1u << i)) ? 'x' : '-';
        out_shell_write(&c, 1);
    }
}

int shell_cmd_users(int argc, char *argv[])
{
    (void)argc;
    (void)argv;
    if (!app_lfs_mounted()) {
        out_shell_printf("littlefs not mounted\r\n");
        return -1;
    }
    if (s_auth_mtx == NULL) {
        s_auth_mtx = xSemaphoreCreateMutex();
    }
    (void)xSemaphoreTake(s_auth_mtx, portMAX_DELAY);
    static char filebuf[2048];
    size_t got = 0;
    int rr = app_lfs_file_read(SHELL_AUTH_USERS_PATH, filebuf, sizeof(filebuf) - 1u, &got);
    if (rr == 0 && got > 0) {
        filebuf[got] = '\0';
        (void)parse_and_load(filebuf, got);
    } else {
        default_bootstrap_user_only();
    }

    out_shell_printf("\r\nUser List:\r\n");
    out_shell_printf("%-20s  %-4s  %-8s  %-6s  %s\r\n", "name", "type", "perm", "pw", "desc");

    Shell *sh = shellGetCurrent();
    ShellCommand *base = (sh != NULL) ? (ShellCommand *)sh->commandList.base : NULL;

    for (int i = 0; i < s_nusers; i++) {
        const char *name = s_rec[i].name;
        const char *pw = (s_rec[i].hash_hex[0] != '\0') ? "sha256" : "nopass";
        uint8_t perm = 0;
        const char *desc = "account";
        if (base != NULL && name != NULL && name[0] != '\0') {
            ShellCommand *u = shellSeekCommand(sh, (char *)name, base, 0);
            if (u != NULL && u->attr.attrs.type == SHELL_TYPE_USER) {
                perm = (uint8_t)u->attr.attrs.permission;
                if (u->data.user.desc != NULL) {
                    desc = u->data.user.desc;
                }
            }
        }

        out_shell_printf("%-20s  USER  ", name);
        print_perm_bits(perm);
        out_shell_printf("  %-6s  %s\r\n", pw, desc);
    }
    out_shell_printf("\r\n");

    (void)xSemaphoreGive(s_auth_mtx);
    return 0;
}
