#include "wifi_cred_store.h"

#include "app_lfs.h"

#include <stdio.h>
#include <string.h>

static int validate_token(const char *s)
{
    if (s == NULL) {
        return -1;
    }
    for (size_t i = 0; s[i] != '\0'; i++) {
        if (s[i] == '|' || s[i] == '\n' || s[i] == '\r') {
            return -1;
        }
    }
    return 0;
}

static void trim_crlf(char *s)
{
    size_t n = strlen(s);
    while (n > 0 && (s[n - 1] == '\n' || s[n - 1] == '\r')) {
        s[--n] = '\0';
    }
}

int wifi_cred_save_entry(const char *ssid, const char *password)
{
    if (ssid == NULL || ssid[0] == '\0' || !app_lfs_mounted()) {
        return -1;
    }
    if (validate_token(ssid) != 0) {
        return -2;
    }
    const char *pw = (password != NULL) ? password : "";
    if (validate_token(pw) != 0) {
        return -2;
    }

    char buf[2048];
    size_t old_len = 0;
    int e = app_lfs_file_read(WIFI_CRED_PATH, buf, sizeof(buf) - 2u, &old_len);
    if (e != 0 && !app_lfs_err_is_noent(e)) {
        return e;
    }
    buf[old_len] = '\0';

    char out[2048];
    size_t oo = 0;
    bool replaced = false;

    const char *rp = buf;
    while (*rp != '\0') {
        const char *eol = strchr(rp, '\n');
        size_t linelen = eol != NULL ? (size_t)(eol - rp) : strlen(rp);
        if (linelen >= 256u) {
            return -1;
        }
        char linebuf[256];
        memcpy(linebuf, rp, linelen);
        linebuf[linelen] = '\0';
        trim_crlf(linebuf);
        rp = (eol != NULL) ? eol + 1 : rp + strlen(rp);

        if (linebuf[0] == '#') {
            int w = snprintf(out + oo, sizeof(out) - oo, "%s\r\n", linebuf);
            if (w < 0 || (size_t)w >= sizeof(out) - oo) {
                return -1;
            }
            oo += (size_t)w;
            continue;
        }
        if (linebuf[0] == '\0') {
            continue;
        }

        char *pipe = strchr(linebuf, '|');
        if (pipe == NULL) {
            continue;
        }
        *pipe = '\0';
        const char *old_pw = pipe + 1;
        int w;
        if (strcmp(linebuf, ssid) == 0) {
            w = snprintf(out + oo, sizeof(out) - oo, "%s|%s\r\n", ssid, pw);
            replaced = true;
        } else {
            w = snprintf(out + oo, sizeof(out) - oo, "%s|%s\r\n", linebuf, old_pw);
        }
        if (w < 0 || (size_t)w >= sizeof(out) - oo) {
            return -1;
        }
        oo += (size_t)w;
    }

    if (!replaced) {
        int w = snprintf(out + oo, sizeof(out) - oo, "%s|%s\r\n", ssid, pw);
        if (w < 0 || (size_t)w >= sizeof(out) - oo) {
            return -1;
        }
        oo += (size_t)w;
    }

    return app_lfs_file_write(WIFI_CRED_PATH, out, oo);
}

int wifi_cred_load_all(wifi_cred_entry_t *out, size_t max_entries)
{
    if (out == NULL || max_entries == 0 || !app_lfs_mounted()) {
        return 0;
    }

    char buf[2048];
    size_t n = 0;
    int e = app_lfs_file_read(WIFI_CRED_PATH, buf, sizeof(buf) - 1u, &n);
    if (e != 0) {
        return 0;
    }
    buf[n] = '\0';

    int count = 0;
    char *save = NULL;
    for (char *line = strtok_r(buf, "\n", &save); line != NULL && (size_t)count < max_entries; line = strtok_r(NULL, "\n", &save)) {
        trim_crlf(line);
        if (line[0] == '\0' || line[0] == '#') {
            continue;
        }
        char *pipe = strchr(line, '|');
        if (pipe == NULL) {
            continue;
        }
        *pipe = '\0';
        wifi_cred_entry_t *eout = &out[count];
        memset(eout, 0, sizeof(*eout));
        strncpy(eout->ssid, line, WIFI_CRED_SSID_MAX - 1u);
        strncpy(eout->password, pipe + 1, WIFI_CRED_PW_MAX - 1u);
        eout->ssid[WIFI_CRED_SSID_MAX - 1u] = '\0';
        eout->password[WIFI_CRED_PW_MAX - 1u] = '\0';
        count++;
    }
    return count;
}
