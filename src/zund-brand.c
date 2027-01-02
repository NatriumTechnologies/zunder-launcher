#define _GNU_SOURCE
#include <dlfcn.h>
#include <pthread.h>
#include <stddef.h>
#include <stdlib.h>
#include <stdio.h>
#include <string.h>

typedef void *(*fn_ucm_new_t)(void);
typedef void *(*fn_script_new_t)(const char *, int, int, const char *const *, const char *const *);
typedef void (*fn_ucm_add_script_t)(void *, void *);
typedef void (*fn_script_unref_t)(void *);
typedef int (*fn_ucm_reg_msg_t)(void *, const char *);
typedef unsigned long (*fn_g_signal_connect_data_t)(void *, const char *, void *, void *, void *, int);
typedef void *(*fn_wk_get_js_val_t)(void *);
typedef char *(*fn_jsc_to_str_t)(void *);
typedef void (*fn_g_free_t)(void *);
typedef void (*fn_gtk_set_title_t)(void *, const char *);
typedef int (*fn_gtk_set_icon_from_file_t)(void *, const char *, void **);
typedef void *(*fn_wv_new_ucm_t)(void *);
typedef void (*fn_g_set_prgname_t)(const char *);
typedef unsigned int (*fn_g_idle_add_t)(int (*)(void *), void *);
typedef void (*fn_wk_run_js_t)(void *, const char *, void *, void *, void *);
typedef void (*fn_wk_load_uri_t)(void *, const char *);
typedef void *(*fn_wk_get_ucm_t)(void *);

static void *g_webview = NULL;

static int eval_js_idle_cb(void *data) {
    char *js = (char *)data;
    if (g_webview && js) {
        fn_wk_run_js_t run_fn = (fn_wk_run_js_t)dlsym(RTLD_DEFAULT, "webkit_web_view_run_javascript");
        if (run_fn) {
            run_fn(g_webview, js, NULL, NULL, NULL);
        }
    }
    free(js);
    return 0;
}

static void *check_updates_thread(void *arg) {
    (void)arg;
    const char *home = getenv("HOME");
    if (!home) home = "/tmp";
    char cmd[512];
    snprintf(cmd, sizeof(cmd), "\"%s/.local/bin/zund-update\" --check-json 2>/dev/null", home);
    char buf[8192];
    buf[0] = '\0';
    FILE *fp = popen(cmd, "r");
    if (fp) {
        size_t total = 0;
        while (total + 1 < sizeof(buf)) {
            size_t n = fread(buf + total, 1, sizeof(buf) - 1 - total, fp);
            if (n == 0) break;
            total += n;
        }
        buf[total] = '\0';
        pclose(fp);
    }
    if (!buf[0]) snprintf(buf, sizeof(buf), "{\"items\":[]}");
    char *js = (char *)malloc(strlen(buf) + 64);
    if (js) {
        sprintf(js, "window.__zundOnUpdates&&window.__zundOnUpdates(%s);", buf);
        fn_g_idle_add_t idle_fn = (fn_g_idle_add_t)dlsym(RTLD_DEFAULT, "g_idle_add");
        if (idle_fn) {
            idle_fn(eval_js_idle_cb, js);
        } else {
            free(js);
        }
    }
    return NULL;
}

static void get_backend_path(char *buf, size_t sz) {
    const char *home = getenv("HOME");
    if (!home) home = "/tmp";
    snprintf(buf, sz, "%s/.config/vodka/runtime-backend", home);
}

static void read_backend(char *out, size_t sz) {
    snprintf(out, sz, "tequila");
    char path[512];
    get_backend_path(path, sizeof(path));
    FILE *f = fopen(path, "r");
    if (!f) return;
    char tmp[64] = {0};
    if (fgets(tmp, sizeof(tmp), f)) {
        tmp[strcspn(tmp, "\r\n \t")] = '\0';
        if (strcmp(tmp, "tequila") == 0 || strcmp(tmp, "larp") == 0 || strcmp(tmp, "vodka") == 0) {
            snprintf(out, sz, "%s", tmp);
        }
    }
    fclose(f);
}

static void write_backend(const char *val) {
    if (!val) return;
    if (strcmp(val, "tequila") != 0 && strcmp(val, "larp") != 0 && strcmp(val, "vodka") != 0) return;
    char path[512];
    get_backend_path(path, sizeof(path));
    FILE *f = fopen(path, "w");
    if (f) {
        fprintf(f, "%s\n", val);
        fclose(f);
    }
}

static void get_env_path(char *buf, size_t sz) {
    const char *home = getenv("HOME");
    if (!home) home = "/tmp";
    snprintf(buf, sz, "%s/.config/vodka/zund-env.conf", home);
}

static void read_env_text(char *out, size_t sz) {
    if (!out || sz == 0) return;
    out[0] = '\0';
    char path[512];
    get_env_path(path, sizeof(path));
    FILE *f = fopen(path, "r");
    if (!f) return;
    size_t n = fread(out, 1, sz - 1, f);
    out[n] = '\0';
    fclose(f);
}

static void apply_env_text(const char *txt) {
    if (!txt) return;
    char copy[4096];
    snprintf(copy, sizeof(copy), "%s", txt);
    char *saveptr = NULL;
    for (char *line = strtok_r(copy, "\r\n", &saveptr); line; line = strtok_r(NULL, "\r\n", &saveptr)) {
        while (*line == ' ' || *line == '\t') line++;
        if (!*line || *line == '#') continue;
        char *eq = strchr(line, '=');
        if (!eq) continue;
        *eq = '\0';
        char *k = line;
        char *v = eq + 1;
        if (*k) setenv(k, v, 1);
    }
}

static void clear_dir_contents(const char *dir) {
    if (!dir || !*dir) return;
    char cmd[768];
    snprintf(cmd, sizeof(cmd), "rm -rf \"%s\"/* 2>/dev/null || true", dir);
    int _rc = system(cmd);
    (void)_rc;
}

static void on_zund_action(void *ucm, void *js_result, void *user_data) {
    (void)ucm;
    (void)user_data;
    fn_wk_get_js_val_t get_val = (fn_wk_get_js_val_t)dlsym(RTLD_DEFAULT, "webkit_javascript_result_get_js_value");
    fn_jsc_to_str_t to_str = (fn_jsc_to_str_t)dlsym(RTLD_DEFAULT, "jsc_value_to_string");
    fn_g_free_t gfree = (fn_g_free_t)dlsym(RTLD_DEFAULT, "g_free");
    if (!get_val || !to_str) return;
    void *val = get_val(js_result);
    if (!val) return;
    char *s = to_str(val);
    if (!s) return;
    if (strcmp(s, "check_updates") == 0) {
        pthread_t th;
        if (pthread_create(&th, NULL, check_updates_thread, NULL) == 0) {
            pthread_detach(th);
        }
    } else if (strcmp(s, "apply_updates") == 0) {
        const char *home = getenv("HOME");
        if (home) {
            char cmd[640];
            snprintf(cmd, sizeof(cmd), "nohup \"%s/.local/bin/zund-update\" --apply --relaunch >/tmp/zund-update.log 2>&1 &", home);
            int _rc = system(cmd);
            (void)_rc;
        }
    } else if (strcmp(s, "clear_cache") == 0) {
        const char *home = getenv("HOME");
        if (home) {
            char d[512];
            snprintf(d, sizeof(d), "%s/.cache/vodka/shaders", home); clear_dir_contents(d);
            snprintf(d, sizeof(d), "%s/.cache/vodka/pipelines", home); clear_dir_contents(d);
            snprintf(d, sizeof(d), "%s/.cache/larp/shaders", home); clear_dir_contents(d);
            snprintf(d, sizeof(d), "%s/.cache/larp/pipelines", home); clear_dir_contents(d);
        }
    } else if (strncmp(s, "open_url:", 9) == 0) {
        const char *url = s + 9;
        if (strncmp(url, "https://", 8) == 0 && !strchr(url, '"') && !strchr(url, '\'')) {
            char cmd[640];
            snprintf(cmd, sizeof(cmd), "xdg-open \"%s\" >/dev/null 2>&1 &", url);
            int _rc = system(cmd);
            (void)_rc;
        }
    } else if (strncmp(s, "save_env:", 9) == 0) {
        const char *body = s + 9;
        char path[512];
        get_env_path(path, sizeof(path));
        FILE *f = fopen(path, "w");
        if (f) {
            fputs(body, f);
            fputc('\n', f);
            fclose(f);
        }
        apply_env_text(body);
    }
    if (gfree) gfree(s);
}

static void on_zund_backend(void *ucm, void *js_result, void *user_data) {
    (void)ucm;
    (void)user_data;
    fn_wk_get_js_val_t get_val = (fn_wk_get_js_val_t)dlsym(RTLD_DEFAULT, "webkit_javascript_result_get_js_value");
    fn_jsc_to_str_t to_str = (fn_jsc_to_str_t)dlsym(RTLD_DEFAULT, "jsc_value_to_string");
    fn_g_free_t gfree = (fn_g_free_t)dlsym(RTLD_DEFAULT, "g_free");
    if (!get_val || !to_str) return;
    void *val = get_val(js_result);
    if (!val) return;
    char *s = to_str(val);
    if (s) {
        write_backend(s);
        if (gfree) gfree(s);
    }
}

static const char *ZUND_JS =
    "(function(){\n"
    "  var PALM_U_SVG = '<svg viewBox=\"0 0 42 40\" style=\"display:inline-block;width:1.12em;height:1.06em;vertical-align:-0.08em;margin:0 -0.04em 0 -0.02em;overflow:visible\" aria-label=\"Ü\">'\n"
    "    + '<circle cx=\"12\" cy=\"5.5\" r=\"2.8\" fill=\"#6d28d9\" stroke=\"#c084fc\" stroke-width=\"0.9\"/>'\n"
    "    + '<circle cx=\"11.1\" cy=\"4.6\" r=\"0.75\" fill=\"#e9d5ff\"/>'\n"
    "    + '<circle cx=\"20.5\" cy=\"5.5\" r=\"2.8\" fill=\"#6d28d9\" stroke=\"#c084fc\" stroke-width=\"0.9\"/>'\n"
    "    + '<circle cx=\"19.6\" cy=\"4.6\" r=\"0.75\" fill=\"#e9d5ff\"/>'\n"
    "    + '<path d=\"M4.5 11.5 C3.5 26, 7.5 37, 18.5 37 C29.5 37, 34 27, 32 14.5 L28.6 14.5 C29.6 24.5, 25.8 31, 18.5 31 C11.4 31, 8.8 23.5, 8.6 11.5 Z\" fill=\"#ffffff\"/>'\n"
    "    + '<path d=\"M4.4 16.2 Q6.6 17.2 8.7 16.0\" fill=\"none\" stroke=\"#09070d\" stroke-width=\"1.15\" stroke-linecap=\"round\"/>'\n"
    "    + '<path d=\"M4.8 22.0 Q7.2 23.2 9.4 21.6\" fill=\"none\" stroke=\"#09070d\" stroke-width=\"1.15\" stroke-linecap=\"round\"/>'\n"
    "    + '<path d=\"M6.8 28.0 Q9.6 28.6 11.2 26.5\" fill=\"none\" stroke=\"#09070d\" stroke-width=\"1.15\" stroke-linecap=\"round\"/>'\n"
    "    + '<path d=\"M11.6 33.4 Q13.8 32.8 14.4 30.4\" fill=\"none\" stroke=\"#09070d\" stroke-width=\"1.15\" stroke-linecap=\"round\"/>'\n"
    "    + '<path d=\"M18.6 36.6 Q19.2 34.0 18.6 31.3\" fill=\"none\" stroke=\"#09070d\" stroke-width=\"1.15\" stroke-linecap=\"round\"/>'\n"
    "    + '<path d=\"M25.4 34.4 Q24.2 32.2 23.4 29.8\" fill=\"none\" stroke=\"#09070d\" stroke-width=\"1.15\" stroke-linecap=\"round\"/>'\n"
    "    + '<path d=\"M30.2 28.5 Q28.2 27.6 26.9 25.8\" fill=\"none\" stroke=\"#09070d\" stroke-width=\"1.15\" stroke-linecap=\"round\"/>'\n"
    "    + '<path d=\"M31.9 21.4 Q30.1 21.2 28.8 19.9\" fill=\"none\" stroke=\"#09070d\" stroke-width=\"1.1\" stroke-linecap=\"round\"/>'\n"
    "    + '<path d=\"M30.3 14.5 C24.5 9.5, 18.5 10.5, 16.5 14.5\" fill=\"none\" stroke=\"#a855f7\" stroke-width=\"2.7\" stroke-linecap=\"round\"/>'\n"
    "    + '<path d=\"M30.3 14.5 C28 7.5, 33 4.5, 38 7.5\" fill=\"none\" stroke=\"#a855f7\" stroke-width=\"2.7\" stroke-linecap=\"round\"/>'\n"
    "    + '<path d=\"M30.3 14.5 C36 11.5, 40.5 14.5, 39.5 19.5\" fill=\"none\" stroke=\"#a855f7\" stroke-width=\"2.7\" stroke-linecap=\"round\"/>'\n"
    "    + '<path d=\"M30.3 14.5 C34.5 18.5, 35.5 23, 31.5 26\" fill=\"none\" stroke=\"#a855f7\" stroke-width=\"2.4\" stroke-linecap=\"round\"/>'\n"
    "    + '<path d=\"M30.3 14.5 C24.5 15.5, 21.5 19.5, 22.5 23.5\" fill=\"none\" stroke=\"#a855f7\" stroke-width=\"2.3\" stroke-linecap=\"round\"/>'\n"
    "    + '</svg>';\n"
    "  var SPLASH_PALM_U_SVG = '<svg viewBox=\"0 0 42 40\" style=\"display:inline-block;width:1.12em;height:1.06em;vertical-align:-0.08em;margin:0 -0.04em 0 -0.02em;overflow:visible\" aria-label=\"Ü\">'\n"
    "    + '<defs><mask id=\"zundStemMask\"><path class=\"zund-stem-reveal\" d=\"M6.5 11.5 C5.5 25, 9 34, 18.5 34 C28 34, 31.5 25, 30.3 14.5\" fill=\"none\" stroke=\"#ffffff\" stroke-width=\"11\" stroke-linecap=\"round\"/></mask></defs>'\n"
    "    + '<g mask=\"url(#zundStemMask)\">'\n"
    "    + '<path d=\"M4.5 11.5 C3.5 26, 7.5 37, 18.5 37 C29.5 37, 34 27, 32 14.5 L28.6 14.5 C29.6 24.5, 25.8 31, 18.5 31 C11.4 31, 8.8 23.5, 8.6 11.5 Z\" fill=\"#ffffff\"/>'\n"
    "    + '<path d=\"M4.4 16.2 Q6.6 17.2 8.7 16.0\" fill=\"none\" stroke=\"#09070d\" stroke-width=\"1.15\" stroke-linecap=\"round\"/>'\n"
    "    + '<path d=\"M4.8 22.0 Q7.2 23.2 9.4 21.6\" fill=\"none\" stroke=\"#09070d\" stroke-width=\"1.15\" stroke-linecap=\"round\"/>'\n"
    "    + '<path d=\"M6.8 28.0 Q9.6 28.6 11.2 26.5\" fill=\"none\" stroke=\"#09070d\" stroke-width=\"1.15\" stroke-linecap=\"round\"/>'\n"
    "    + '<path d=\"M11.6 33.4 Q13.8 32.8 14.4 30.4\" fill=\"none\" stroke=\"#09070d\" stroke-width=\"1.15\" stroke-linecap=\"round\"/>'\n"
    "    + '<path d=\"M18.6 36.6 Q19.2 34.0 18.6 31.3\" fill=\"none\" stroke=\"#09070d\" stroke-width=\"1.15\" stroke-linecap=\"round\"/>'\n"
    "    + '<path d=\"M25.4 34.4 Q24.2 32.2 23.4 29.8\" fill=\"none\" stroke=\"#09070d\" stroke-width=\"1.15\" stroke-linecap=\"round\"/>'\n"
    "    + '<path d=\"M30.2 28.5 Q28.2 27.6 26.9 25.8\" fill=\"none\" stroke=\"#09070d\" stroke-width=\"1.15\" stroke-linecap=\"round\"/>'\n"
    "    + '<path d=\"M31.9 21.4 Q30.1 21.2 28.8 19.9\" fill=\"none\" stroke=\"#09070d\" stroke-width=\"1.1\" stroke-linecap=\"round\"/>'\n"
    "    + '</g>'\n"
    "    + '<path class=\"zund-frond zund-f1\" d=\"M30.3 14.5 C24.5 9.5, 18.5 10.5, 16.5 14.5\" fill=\"none\" stroke=\"#a855f7\" stroke-width=\"2.7\" stroke-linecap=\"round\"/>'\n"
    "    + '<path class=\"zund-frond zund-f2\" d=\"M30.3 14.5 C28 7.5, 33 4.5, 38 7.5\" fill=\"none\" stroke=\"#a855f7\" stroke-width=\"2.7\" stroke-linecap=\"round\"/>'\n"
    "    + '<path class=\"zund-frond zund-f3\" d=\"M30.3 14.5 C36 11.5, 40.5 14.5, 39.5 19.5\" fill=\"none\" stroke=\"#a855f7\" stroke-width=\"2.7\" stroke-linecap=\"round\"/>'\n"
    "    + '<path class=\"zund-frond zund-f4\" d=\"M30.3 14.5 C34.5 18.5, 35.5 23, 31.5 26\" fill=\"none\" stroke=\"#a855f7\" stroke-width=\"2.4\" stroke-linecap=\"round\"/>'\n"
    "    + '<path class=\"zund-frond zund-f5\" d=\"M30.3 14.5 C24.5 15.5, 21.5 19.5, 22.5 23.5\" fill=\"none\" stroke=\"#a855f7\" stroke-width=\"2.3\" stroke-linecap=\"round\"/>'\n"
    "    + '<circle class=\"zund-ring zund-r1\" cx=\"12\" cy=\"5.5\" r=\"3.2\" fill=\"none\" stroke=\"#c084fc\" stroke-width=\"1.2\"/>'\n"
    "    + '<circle class=\"zund-ring zund-r2\" cx=\"20.5\" cy=\"5.5\" r=\"3.2\" fill=\"none\" stroke=\"#c084fc\" stroke-width=\"1.2\"/>'\n"
    "    + '<g class=\"zund-coco zund-c1\"><circle cx=\"12\" cy=\"5.5\" r=\"2.8\" fill=\"#6d28d9\" stroke=\"#c084fc\" stroke-width=\"0.9\"/><circle cx=\"11.1\" cy=\"4.6\" r=\"0.75\" fill=\"#e9d5ff\"/></g>'\n"
    "    + '<g class=\"zund-coco zund-c2\"><circle cx=\"20.5\" cy=\"5.5\" r=\"2.8\" fill=\"#6d28d9\" stroke=\"#c084fc\" stroke-width=\"0.9\"/><circle cx=\"19.6\" cy=\"4.6\" r=\"0.75\" fill=\"#e9d5ff\"/></g>'\n"
    "    + '</svg>';\n"
    "  function showSplash(){\n"
    "    if(window.__zundSplashShown) return;\n"
    "    window.__zundSplashShown = true;\n"
    "    var host = document.body || document.documentElement;\n"
    "    if(!host) return;\n"
    "    var wrap = document.createElement('div');\n"
    "    wrap.id = 'zund-load-splash';\n"
    "    wrap.innerHTML = '<style>'\n"
    "      + '#zund-load-splash{position:fixed;inset:0;z-index:2147483647;background:#000000;display:flex;flex-direction:column;align-items:center;justify-content:center;pointer-events:none;opacity:1;transition:opacity 0.72s cubic-bezier(0.22,1,0.36,1);}'\n"
    "      + '#zund-load-splash.zund-fade-out{opacity:0;}'\n"
    "      + '#zund-load-splash .zund-splash-inner{display:flex;flex-direction:column;align-items:center;gap:14px;transition:transform 0.72s cubic-bezier(0.22,1,0.36,1),opacity 0.55s ease;filter:drop-shadow(0 0 28px rgba(168,85,247,0.45));}'\n"
    "      + '#zund-load-splash.zund-fade-out .zund-splash-inner{transform:scale(1.06);opacity:0;}'\n"
    "      + '#zund-load-splash .zund-splash-word{display:inline-flex;align-items:baseline;font-family:Archivo,Inter,system-ui,sans-serif;font-size:3.5rem;font-weight:900;font-style:italic;letter-spacing:0.04em;color:#ffffff;line-height:1;}'\n"
    "      + '#zund-load-splash .zund-letters{opacity:1;}'\n"
    "      + '#zund-load-splash .zund-splash-badge{background:#a855f7;color:#ffffff;font-family:Inter,system-ui,sans-serif;font-size:0.78rem;font-weight:700;letter-spacing:0.18em;padding:4px 12px;border-radius:6px;text-transform:uppercase;opacity:1;}'\n"
    "      + '#zund-load-splash .zund-stem-reveal{stroke-dasharray:84;stroke-dashoffset:84;animation:zundStemGrow 0.65s cubic-bezier(0.22,1,0.36,1) 0.08s forwards;}'\n"
    "      + '#zund-load-splash .zund-frond{stroke-dasharray:30;stroke-dashoffset:30;opacity:0;}'\n"
    "      + '#zund-load-splash .zund-f1{animation:zundLeafOut 0.42s cubic-bezier(0.16,1,0.3,1) 0.56s forwards;}'\n"
    "      + '#zund-load-splash .zund-f2{animation:zundLeafOut 0.42s cubic-bezier(0.16,1,0.3,1) 0.63s forwards;}'\n"
    "      + '#zund-load-splash .zund-f3{animation:zundLeafOut 0.42s cubic-bezier(0.16,1,0.3,1) 0.70s forwards;}'\n"
    "      + '#zund-load-splash .zund-f4{animation:zundLeafOut 0.42s cubic-bezier(0.16,1,0.3,1) 0.76s forwards;}'\n"
    "      + '#zund-load-splash .zund-f5{animation:zundLeafOut 0.42s cubic-bezier(0.16,1,0.3,1) 0.82s forwards;}'\n"
    "      + '#zund-load-splash .zund-coco{opacity:0;transform-box:fill-box;transform-origin:center;}'\n"
    "      + '#zund-load-splash .zund-c1{animation:zundCocoDrop 0.48s cubic-bezier(0.34,1.56,0.64,1) 0.92s forwards;}'\n"
    "      + '#zund-load-splash .zund-c2{animation:zundCocoDrop 0.48s cubic-bezier(0.34,1.56,0.64,1) 1.04s forwards;}'\n"
    "      + '#zund-load-splash .zund-ring{opacity:0;transform-box:fill-box;transform-origin:center;}'\n"
    "      + '#zund-load-splash .zund-r1{animation:zundRingPop 0.55s ease-out 1.08s forwards;}'\n"
    "      + '#zund-load-splash .zund-r2{animation:zundRingPop 0.55s ease-out 1.20s forwards;}'\n"
    "      + '@keyframes zundStemGrow{0%{stroke-dashoffset:84;}100%{stroke-dashoffset:0;}}'\n"
    "      + '@keyframes zundLeafOut{0%{stroke-dashoffset:30;opacity:0;}20%{opacity:1;}100%{stroke-dashoffset:0;opacity:1;}}'\n"
    "      + '@keyframes zundCocoDrop{0%{opacity:0;transform:translateY(-12px) scale(0.2);}65%{opacity:1;transform:translateY(1.5px) scale(1.22);}100%{opacity:1;transform:translateY(0) scale(1);}}'\n"
    "      + '@keyframes zundRingPop{0%{opacity:0.95;transform:scale(0.6);}100%{opacity:0;transform:scale(2.3);}}'\n"
    "      + '</style>'\n"
    "      + '<div class=\"zund-splash-inner\">'\n"
    "      + '<div class=\"zund-splash-word\"><span>Z</span>' + SPLASH_PALM_U_SVG + '<span>NDER</span></div>'\n"
    "      + '<div class=\"zund-splash-badge\">BY SIEGE</div>'\n"
    "      + '</div>';\n"
    "    host.appendChild(wrap);\n"
    "    setTimeout(function(){ wrap.classList.add('zund-fade-out'); }, 1800);\n"
    "    setTimeout(function(){ if(wrap.parentNode) wrap.parentNode.removeChild(wrap); }, 2600);\n"
    "  }\n"
    "  function ensurePicker(){\n"
    "    if(document.getElementById('zund-launch-with-row')) return;\n"
    "    var labels = {tequila:'Tequila', larp:'LarpCity', vodka:'VODKA Classic'};\n"
    "    var all = document.querySelectorAll('button,a,div,span');\n"
    "    var m = null;\n"
    "    for(var i=all.length-1;i>=0;i--){\n"
    "      var el = all[i];\n"
    "      if(!el) continue;\n"
    "      var t = (el.textContent || '').trim().toLowerCase();\n"
    "      if(t !== 'launch options') continue;\n"
    "      var r = el.getBoundingClientRect();\n"
    "      if(r.width === 0 || r.height === 0) continue;\n"
    "      var cur = el.parentElement;\n"
    "      for(var up=0;up<8 && cur;up++){\n"
    "        var ct = (cur.textContent || '').toLowerCase();\n"
    "        if(ct.indexOf('prepare shaders') !== -1 && ct.indexOf('mods') !== -1 && ct.indexOf('console profile') === -1){\n"
    "          m = cur;\n"
    "          break;\n"
    "        }\n"
    "        cur = cur.parentElement;\n"
    "      }\n"
    "      if(m) break;\n"
    "    }\n"
    "    if(!m) return;\n"
    "    var sib = m.querySelector('button,[role=\"menuitem\"]');\n"
    "    var sibCs = sib ? getComputedStyle(sib) : null;\n"
    "    var pad = sibCs ? sibCs.padding : '9px 12px';\n"
    "    var fsz = sibCs ? sibCs.fontSize : '13px';\n"
    "    var fwt = sibCs ? sibCs.fontWeight : '500';\n"
    "    var rad = sibCs ? sibCs.borderRadius : '8px';\n"
    "    if(!document.getElementById('zund-lw-style')){\n"
    "      var st = document.createElement('style');\n"
    "      st.id = 'zund-lw-style';\n"
    "      st.textContent = ''\n"
    "        + '#zund-launch-with-row{position:relative;display:flex;align-items:center;justify-content:space-between;width:100%;border:none;background:transparent;color:#ffffff;font-family:inherit;cursor:pointer;text-align:left;box-sizing:border-box;transition:background 0.12s;}'\n"
    "        + '#zund-launch-with-row:hover{background:#1d1d1d;}'\n"
    "        + '#zund-launch-with-row .zund-lw-left{display:flex;align-items:center;gap:10px;}'\n"
    "        + '#zund-launch-with-row .zund-lw-ico{width:15px;height:15px;flex-shrink:0;opacity:0.92;}'\n"
    "        + '#zund-launch-with-row .zund-lw-val{color:#a855f7;font-weight:600;}'\n"
    "        + '#zund-launch-with-row .zund-lw-arr{opacity:0.65;font-size:12px;margin-left:12px;}'\n"
    "        + '#zund-launch-with-sub{position:absolute;right:calc(100% + 6px);bottom:0;min-width:150px;padding:6px;border-radius:12px;background:#0e0e0e;border:1px solid #2c2c2c;box-shadow:0 12px 30px rgba(0,0,0,0.85);display:none;flex-direction:column;gap:2px;z-index:2147483640;}'\n"
    "        + '#zund-launch-with-row:hover #zund-launch-with-sub,#zund-launch-with-row.open #zund-launch-with-sub{display:flex;}'\n"
    "        + '#zund-launch-with-sub button{display:flex;align-items:center;justify-content:space-between;width:100%;padding:8px 10px;border:none;border-radius:8px;background:transparent;color:#c2c2c2;font-family:inherit;font-size:13px;font-weight:500;cursor:pointer;text-align:left;}'\n"
    "        + '#zund-launch-with-sub button:hover{background:#1d1d1d;color:#ffffff;}'\n"
    "        + '#zund-launch-with-sub button.active{background:#a855f7;color:#ffffff;font-weight:600;}';\n"
    "      document.head.appendChild(st);\n"
    "    }\n"
    "    if(getComputedStyle(m).overflow !== 'visible') m.style.overflow = 'visible';\n"
    "    var row = document.createElement('div');\n"
    "    row.id = 'zund-launch-with-row';\n"
    "    row.setAttribute('role', 'menuitem');\n"
    "    row.style.padding = pad;\n"
    "    row.style.fontSize = fsz;\n"
    "    row.style.fontWeight = fwt;\n"
    "    row.style.borderRadius = rad;\n"
    "    row.innerHTML = '<span class=\"zund-lw-left\">'\n"
    "      + '<svg class=\"zund-lw-ico\" viewBox=\"0 0 24 24\" fill=\"none\" stroke=\"currentColor\" stroke-width=\"2\" stroke-linecap=\"round\" stroke-linejoin=\"round\"><polygon points=\"12 2 2 7 12 12 22 7 12 2\"/><polyline points=\"2 17 12 22 22 17\"/><polyline points=\"2 12 12 17 22 12\"/></svg>'\n"
    "      + '<span>Launch with: <span class=\"zund-lw-val\" id=\"zund-lw-val\"></span></span></span>'\n"
    "      + '<span class=\"zund-lw-arr\">‹</span>'\n"
    "      + '<div id=\"zund-launch-with-sub\">'\n"
    "      + '<button type=\"button\" data-rt=\"tequila\"><span>Tequila</span><span></span></button>'\n"
    "      + '<button type=\"button\" data-rt=\"larp\"><span>LarpCity</span><span></span></button>'\n"
    "      + '<button type=\"button\" data-rt=\"vodka\"><span>VODKA Classic</span><span></span></button>'\n"
    "      + '</div>';\n"
    "    var valEl = row.querySelector('#zund-lw-val');\n"
    "    var opts = row.querySelectorAll('#zund-launch-with-sub button');\n"
    "    function sync(val){\n"
    "      valEl.textContent = labels[val] || 'Tequila';\n"
    "      for(var k=0;k<opts.length;k++){\n"
    "        var on = opts[k].getAttribute('data-rt') === val;\n"
    "        opts[k].classList.toggle('active', on);\n"
    "        opts[k].lastElementChild.textContent = on ? '✓' : '';\n"
    "      }\n"
    "    }\n"
    "    sync(window.__zundInitialBackend || 'tequila');\n"
    "    row.addEventListener('click', function(e){\n"
    "      e.stopPropagation();\n"
    "      row.classList.toggle('open');\n"
    "    });\n"
    "    for(var k=0;k<opts.length;k++){\n"
    "      opts[k].addEventListener('click', function(e){\n"
    "        e.stopPropagation();\n"
    "        var v = this.getAttribute('data-rt');\n"
    "        window.__zundInitialBackend = v;\n"
    "        sync(v);\n"
    "        row.classList.remove('open');\n"
    "        try{ window.webkit.messageHandlers.zundBackend.postMessage(v); }catch(err){}\n"
    "      });\n"
    "    }\n"
    "    m.appendChild(row);\n"
    "    var clr = document.createElement('div');\n"
    "    clr.id = 'zund-clear-cache-row';\n"
    "    clr.setAttribute('role', 'menuitem');\n"
    "    clr.style.cssText = 'display:flex;align-items:center;gap:8px;cursor:pointer;color:inherit;';\n"
    "    clr.style.padding = pad; clr.style.fontSize = fsz; clr.style.fontWeight = fwt; clr.style.borderRadius = rad;\n"
    "    clr.innerHTML = '<svg class=\"zund-lw-ico\" viewBox=\"0 0 24 24\" fill=\"none\" stroke=\"currentColor\" stroke-width=\"2\" stroke-linecap=\"round\" stroke-linejoin=\"round\"><polyline points=\"3 6 5 6 21 6\"/><path d=\"M19 6l-1 14a2 2 0 0 1-2 2H8a2 2 0 0 1-2-2L5 6\"/><path d=\"M10 11v6\"/><path d=\"M14 11v6\"/></svg><span>Clear shader cache</span>';\n"
    "    clr.addEventListener('click', function(e){\n"
    "      e.stopPropagation();\n"
    "      try{ window.webkit.messageHandlers.zundAction.postMessage('clear_cache'); }catch(err){}\n"
    "      clr.lastElementChild.textContent = 'Shader cache cleared ✓';\n"
    "      clr.lastElementChild.style.color = '#a855f7';\n"
    "      setTimeout(function(){ clr.lastElementChild.textContent = 'Clear shader cache'; clr.lastElementChild.style.color = ''; }, 1800);\n"
    "    });\n"
    "    m.appendChild(clr);\n"
    "    var dbg = document.createElement('div');\n"
    "    dbg.id = 'zund-debug-env-row';\n"
    "    dbg.setAttribute('role', 'menuitem');\n"
    "    dbg.style.cssText = 'display:flex;align-items:center;gap:8px;cursor:pointer;color:inherit;';\n"
    "    dbg.style.padding = pad; dbg.style.fontSize = fsz; dbg.style.fontWeight = fwt; dbg.style.borderRadius = rad;\n"
    "    dbg.innerHTML = '<svg class=\"zund-lw-ico\" viewBox=\"0 0 24 24\" fill=\"none\" stroke=\"currentColor\" stroke-width=\"2\" stroke-linecap=\"round\" stroke-linejoin=\"round\"><polyline points=\"4 17 10 11 4 5\"/><line x1=\"12\" y1=\"19\" x2=\"20\" y2=\"19\"/></svg><span>Debug / Env overrides</span>';\n"
    "    function closePlayMenu(){\n"
    "      var btn = document.querySelector('button[aria-expanded=\"true\"]');\n"
    "      if(btn){ btn.click(); return; }\n"
    "      var bs = document.querySelectorAll('button');\n"
    "      for(var i=bs.length-1;i>=0;i--){\n"
    "        if(bs[i].closest('[role=\"menu\"]')) continue;\n"
    "        var prev = bs[i].previousElementSibling;\n"
    "        var r = bs[i].getBoundingClientRect();\n"
    "        if(prev && r.width > 0 && r.width < 56 && /^play$/i.test((prev.textContent || '').trim())){ bs[i].click(); return; }\n"
    "      }\n"
    "    }\n"
    "    dbg.addEventListener('click', function(e){\n"
    "      e.stopPropagation();\n"
    "      closePlayMenu();\n"
    "      openDebugModal();\n"
    "    });\n"
    "    m.appendChild(dbg);\n"
    "    var upd = document.createElement('div');\n"
    "    upd.id = 'zund-check-updates-row';\n"
    "    upd.setAttribute('role', 'menuitem');\n"
    "    upd.style.cssText = 'display:flex;align-items:center;gap:8px;cursor:pointer;color:inherit;';\n"
    "    upd.style.padding = pad; upd.style.fontSize = fsz; upd.style.fontWeight = fwt; upd.style.borderRadius = rad;\n"
    "    upd.innerHTML = '<svg class=\"zund-lw-ico\" viewBox=\"0 0 24 24\" fill=\"none\" stroke=\"currentColor\" stroke-width=\"2\" stroke-linecap=\"round\" stroke-linejoin=\"round\"><polyline points=\"23 4 23 10 17 10\"/><path d=\"M20.49 15a9 9 0 1 1-2.12-9.36L23 10\"/></svg><span>Check for updates</span>';\n"
    "    upd.addEventListener('click', function(e){\n"
    "      e.stopPropagation();\n"
    "      closePlayMenu();\n"
    "      openUpdateModal();\n"
    "    });\n"
    "    m.appendChild(upd);\n"
    "  }\n"
    "  function openUpdateModal(){\n"
    "    var old = document.getElementById('zund-update-modal');\n"
    "    if(old) old.remove();\n"
    "    var ov = document.createElement('div');\n"
    "    ov.id = 'zund-update-modal';\n"
    "    ov.style.cssText = 'position:fixed;inset:0;z-index:2147483647;background:rgba(0,0,0,0.75);display:flex;align-items:center;justify-content:center;font-family:Inter,system-ui,sans-serif;';\n"
    "    var card = document.createElement('div');\n"
    "    card.style.cssText = 'width:460px;max-width:92vw;background:#0a0a0c;border:1px solid #2c2c2c;border-radius:12px;padding:18px;color:#fff;box-shadow:0 20px 50px rgba(0,0,0,0.85);';\n"
    "    card.innerHTML = '<div style=\"display:flex;justify-content:space-between;align-items:center;margin-bottom:12px;\"><strong style=\"font-size:14px;\">Updates</strong><button id=\"zu-x\" style=\"background:none;border:none;color:#888;font-size:18px;cursor:pointer;\">×</button></div>'\n"
    "      + '<div id=\"zu-list\" style=\"display:flex;flex-direction:column;gap:8px;margin-bottom:14px;font-size:12px;color:#a1a1aa;\">Checking latest versions...</div>'\n"
    "      + '<div style=\"display:flex;justify-content:flex-end;gap:8px;\"><button id=\"zu-recheck\" style=\"background:#18181b;color:#fff;border:1px solid #2c2c2c;border-radius:8px;padding:6px 14px;cursor:pointer;font-size:12px;\">Recheck</button><button id=\"zu-apply\" disabled style=\"background:#a855f7;color:#fff;border:none;border-radius:8px;padding:6px 14px;cursor:pointer;font-size:12px;font-weight:600;opacity:0.5;\">Update & Relaunch</button></div>';\n"
    "    ov.appendChild(card);\n"
    "    document.body.appendChild(ov);\n"
    "    var listEl = card.querySelector('#zu-list');\n"
    "    var applyBtn = card.querySelector('#zu-apply');\n"
    "    window.__zundOnUpdates = function(data){\n"
    "      var items = (data && data.items) ? data.items : [];\n"
    "      if(!items.length){ listEl.textContent = 'Could not check updates.'; return; }\n"
    "      var anyOutdated = false;\n"
    "      listEl.innerHTML = '';\n"
    "      items.forEach(function(it){\n"
    "        if(!it.upToDate) anyOutdated = true;\n"
    "        var row = document.createElement('div');\n"
    "        row.style.cssText = 'display:flex;justify-content:space-between;align-items:center;background:#111;border:1px solid #222;border-radius:8px;padding:8px 10px;';\n"
    "        var badge = it.note ? '<span style=\"color:#71717a;font-size:11px;\">' + it.note + '</span>' : (it.upToDate ? '<span style=\"color:#a855f7;font-size:11px;font-weight:600;\">Up to date</span>' : '<span style=\"color:#ffffff;background:#a855f7;padding:2px 8px;border-radius:99px;font-size:11px;font-weight:600;\">' + it.current + ' → ' + it.latest + '</span>');\n"
    "        row.innerHTML = '<div><div style=\"color:#fff;font-weight:600;\">' + it.name + '</div><div style=\"color:#71717a;font-size:11px;\">Installed: ' + it.current + '</div></div>' + badge;\n"
    "        listEl.appendChild(row);\n"
    "      });\n"
    "      applyBtn.disabled = !anyOutdated;\n"
    "      applyBtn.style.opacity = anyOutdated ? '1' : '0.5';\n"
    "      applyBtn.textContent = anyOutdated ? 'Update all & Relaunch' : 'All up to date';\n"
    "    };\n"
    "    function triggerCheck(){ listEl.textContent = 'Checking latest versions...'; applyBtn.disabled = true; applyBtn.style.opacity = '0.5'; try{ window.webkit.messageHandlers.zundAction.postMessage('check_updates'); }catch(err){} }\n"
    "    card.querySelector('#zu-x').onclick = function(){ ov.remove(); };\n"
    "    card.querySelector('#zu-recheck').onclick = triggerCheck;\n"
    "    applyBtn.onclick = function(){\n"
    "      applyBtn.disabled = true; applyBtn.textContent = 'Updating & relaunching...';\n"
    "      try{ window.webkit.messageHandlers.zundAction.postMessage('apply_updates'); }catch(err){}\n"
    "    };\n"
    "    triggerCheck();\n"
    "  }\n"
    "  function openDebugModal(){\n"
    "    var old = document.getElementById('zund-debug-modal');\n"
    "    if(old) old.remove();\n"
    "    var cur = (window.__zundInitialEnv || '').trim();\n"
    "    var lines = cur ? cur.split(/\\r?\\n/).filter(Boolean) : [];\n"
    "    var presets = [\n"
    "      {k:'LARP_MESH_PACK', v:'0', label:'Mesh packing off (Tequila v1.1.0)'},\n"
    "      {k:'LARP_DRIVER_CACHE_TRIM', v:'1', label:'Trim NVIDIA DXCache every 60s'},\n"
    "      {k:'LARP_PC_KEPT_BY_ROOM', v:'1', label:'Dynamic texture cache scaling'},\n"
    "      {k:'LARP_FAST_DEFAULTS', v:'1', label:'Tequila fast performance defaults'}\n"
    "    ];\n"
    "    var ov = document.createElement('div');\n"
    "    ov.id = 'zund-debug-modal';\n"
    "    ov.style.cssText = 'position:fixed;inset:0;z-index:2147483647;background:rgba(0,0,0,0.72);display:flex;align-items:center;justify-content:center;font-family:Inter,system-ui,sans-serif;';\n"
    "    var card = document.createElement('div');\n"
    "    card.style.cssText = 'width:440px;max-width:92vw;background:#0a0a0c;border:1px solid #2c2c2c;border-radius:12px;padding:18px;color:#fff;box-shadow:0 20px 50px rgba(0,0,0,0.85);';\n"
    "    card.innerHTML = '<div style=\"display:flex;justify-content:space-between;align-items:center;margin-bottom:12px;\"><strong style=\"font-size:14px;\">Debug / Env Overrides</strong><button id=\"zd-x\" style=\"background:none;border:none;color:#888;font-size:18px;cursor:pointer;\">×</button></div>'\n"
    "      + '<div id=\"zd-toggles\" style=\"display:flex;flex-direction:column;gap:8px;margin-bottom:12px;\"></div>'\n"
    "      + '<div style=\"font-size:11px;color:#888;margin-bottom:6px;\">Custom KEY=VALUE lines (applied to runner):</div>'\n"
    "      + '<textarea id=\"zd-ta\" rows=\"5\" style=\"width:100%;box-sizing:border-box;background:#000;color:#e4e4e7;border:1px solid #2c2c2c;border-radius:8px;padding:8px;font-family:monospace;font-size:12px;resize:vertical;\"></textarea>'\n"
    "      + '<div style=\"display:flex;justify-content:flex-end;gap:8px;margin-top:12px;\"><button id=\"zd-cancel\" style=\"background:#18181b;color:#fff;border:1px solid #2c2c2c;border-radius:8px;padding:6px 14px;cursor:pointer;font-size:12px;\">Cancel</button><button id=\"zd-save\" style=\"background:#a855f7;color:#fff;border:none;border-radius:8px;padding:6px 14px;cursor:pointer;font-size:12px;font-weight:600;\">Save</button></div>';\n"
    "    ov.appendChild(card);\n"
    "    document.body.appendChild(ov);\n"
    "    var ta = card.querySelector('#zd-ta');\n"
    "    ta.value = lines.join('\\n');\n"
    "    var tg = card.querySelector('#zd-toggles');\n"
    "    presets.forEach(function(p){\n"
    "      var row = document.createElement('label');\n"
    "      row.style.cssText = 'display:flex;align-items:center;justify-content:space-between;background:#111;border:1px solid #222;border-radius:8px;padding:7px 10px;font-size:12px;cursor:pointer;';\n"
    "      var cb = document.createElement('input');\n"
    "      cb.type = 'checkbox';\n"
    "      cb.style.accentColor = '#a855f7';\n"
    "      cb.checked = lines.some(function(l){ return l.trim() === (p.k + '=' + p.v); });\n"
    "      cb.addEventListener('change', function(){\n"
    "        var curLines = ta.value.split(/\\r?\\n/).map(function(l){ return l.trim(); }).filter(function(l){ return l && l.indexOf(p.k + '=') !== 0; });\n"
    "        if(cb.checked) curLines.push(p.k + '=' + p.v);\n"
    "        ta.value = curLines.join('\\n');\n"
    "      });\n"
    "      var sp = document.createElement('span'); sp.textContent = p.label + ' (' + p.k + '=' + p.v + ')';\n"
    "      row.appendChild(sp); row.appendChild(cb); tg.appendChild(row);\n"
    "    });\n"
    "    card.querySelector('#zd-x').onclick = function(){ ov.remove(); };\n"
    "    card.querySelector('#zd-cancel').onclick = function(){ ov.remove(); };\n"
    "    card.querySelector('#zd-save').onclick = function(){\n"
    "      window.__zundInitialEnv = ta.value;\n"
    "      try{ window.webkit.messageHandlers.zundAction.postMessage('save_env:' + ta.value); }catch(err){}\n"
    "      ov.remove();\n"
    "    };\n"
    "  }\n"
    "  function brand(root){\n"
    "    if(!root) return;\n"
    "    if(root.id === 'zund-load-splash' || root.id === 'zund-launch-with-row') return;\n"
    "    if(root.closest && (root.closest('#zund-load-splash') || root.closest('#zund-launch-with-row'))) return;\n"
    "    var w = document.createTreeWalker(root, NodeFilter.SHOW_TEXT, null, false);\n"
    "    var n;\n"
    "    var nodes = [];\n"
    "    while((n = w.nextNode())) nodes.push(n);\n"
    "    for(var i=0;i<nodes.length;i++){\n"
    "      n = nodes[i];\n"
    "      var t = n.nodeValue;\n"
    "      if(!t) continue;\n"
    "      var p = n.parentElement;\n"
    "      if(!p || (p.closest && (p.closest('#zund-load-splash') || p.closest('#zund-launch-with-row')))) continue;\n"
    "      if(p.dataset && p.dataset.zundBranded) continue;\n"
    "      if(/by\\s*skuza/i.test(t)){\n"
    "        n.nodeValue = t.replace(/by\\s*skuza/ig, 'by siege');\n"
    "        p.dataset.zundBranded = '1';\n"
    "      } else if(/skuza/i.test(t)){\n"
    "        n.nodeValue = t.replace(/skuza/ig, 'siege');\n"
    "        p.dataset.zundBranded = '1';\n"
    "      } else if(t.trim() === 'VODKA' && p.closest && p.closest('aside,nav,header,div')){\n"
    "        var rect = p.getBoundingClientRect();\n"
    "        if(rect.top < 140 && rect.left < 240){\n"
    "          p.innerHTML = '<span style=\"display:inline-flex;align-items:baseline;font-size:0.8em;font-style:italic;letter-spacing:0.01em;white-space:nowrap\">Z' + PALM_U_SVG + 'NDER</span>';\n"
    "          p.dataset.zundBranded = '1';\n"
    "        } else {\n"
    "          n.nodeValue = t.replace(/VODKA/g, 'ZÜNDER');\n"
    "        }\n"
    "      } else if(/\\bv0\\.7\\.7\\b/.test(t)){\n"
    "        n.nodeValue = t.replace(/\\bv0\\.7\\.7\\b/g, 'v1.1.0');\n"
    "        p.dataset.zundBranded = '1';\n"
    "      } else if(/vodka/i.test(t) && !/\\/vodka|vodka\\.exe|vodka-launcher/i.test(t)){\n"
    "        n.nodeValue = t.replace(/vodka/ig, 'ZÜNDER');\n"
    "      }\n"
    "    }\n"
    "  }\n"
    "  function ensureDefaultTheme(){\n"
    "    var root = document.documentElement;\n"
    "    if(root && root.style){\n"
    "      var vars = {'--accent':'#a855f7','--accent-fg':'#ffffff','--bg':'#000000','--bg-elevated':'#080808','--border':'#2c2c2c','--border-strong':'#686868','--fg':'#ffffff','--fg-muted':'#c2c2c2','--fg-subtle':'#808080','--ok':'#a855f7','--surface':'#111111','--surface-hover':'#1d1d1d'};\n"
    "      for(var k in vars){ if(root.style.getPropertyValue(k) !== vars[k]) root.style.setProperty(k, vars[k], 'important'); }\n"
    "    }\n"
    "    if(document.getElementById('zund-default-theme')) return;\n"
    "    var st = document.createElement('style');\n"
    "    st.id = 'zund-default-theme';\n"
    "    st.textContent = ':root{--accent:#a855f7 !important;--accent-fg:#ffffff !important;--bg:#000000 !important;--bg-elevated:#080808 !important;--border:#2c2c2c !important;--border-strong:#686868 !important;--fg:#ffffff !important;--fg-muted:#c2c2c2 !important;--fg-subtle:#808080 !important;--ok:#a855f7 !important;--surface:#111111 !important;--surface-hover:#1d1d1d !important;}';\n"
    "    (document.head || document.documentElement).appendChild(st);\n"
    "  }\n"
    "  var NATRIUM_ICON = 'data:image/png;base64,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';\n"
    "  function patchSidebarCards(){\n"
    "    var els = document.querySelectorAll('aside a, aside button, nav a, nav button');\n"
    "    for(var i=0;i<els.length;i++){\n"
    "      var el = els[i];\n"
    "      if(el.dataset && el.dataset.zundCardPatched) continue;\n"
    "      var txt = (el.textContent || '');\n"
    "      if(/fluxer/i.test(txt)){\n"
    "        el.dataset.zundCardPatched = '1';\n"
    "        el.style.cssText = 'display:flex;align-items:center;gap:10px;width:100%;padding:9px 10px;border-radius:10px;background:#0b0b0d;border:1px solid #2c2c2c;color:#ffffff;text-align:left;cursor:pointer;box-sizing:border-box;text-decoration:none;';\n"
    "        el.innerHTML = '<svg viewBox=\"0 0 24 24\" width=\"26\" height=\"26\" fill=\"#ffffff\" shape-rendering=\"geometricPrecision\" style=\"flex-shrink:0;\"><polygon points=\"2,4.5 7.2,2.2 22,19.8 16.8,21.8\"/><polygon points=\"2,7.4 7.4,13.6 2,19.8\"/><polygon points=\"22,3.4 15.8,11.6 22,17.8\"/><polygon points=\"10.8,5.6 19.6,2.2 14.4,9.2\"/><polygon points=\"4.2,21.2 8.6,15 13.4,20.4\"/></svg>'\n"
    "        el.innerHTML = '<svg viewBox=\"0 0 219 219\" width=\"22\" height=\"22\" fill=\"#ffffff\" style=\"flex-shrink:0;\"><g transform=\"translate(0,219) scale(0.1,-0.1)\"><path d=\"M1920 1944 c-289 -121 -791 -338 -795 -343 -5 -9 293 -371 305 -371 6 0 456 572 521 660 35 49 62 90 58 90 -2 -1 -42 -17 -89 -36z\"></path><path d=\"M428 1888 l-238 -80 0 -786 c0 -680 2 -784 14 -772 8 8 57 89 109 180 51 91 153 267 225 391 73 125 132 232 132 238 0 12 -354 572 -443 701 -30 42 47 -45 188 -215 198 -239 323 -389 567 -681 106 -127 263 -316 348 -419 85 -103 165 -199 177 -214 l22 -26 238 81 238 81 2 784 c1 505 -2 779 -8 769 -5 -8 -95 -166 -200 -350 -105 -184 -207 -361 -226 -393 -19 -32 -33 -66 -31 -75 3 -10 103 -170 222 -357 119 -187 209 -331 198 -320 -11 11 -124 146 -253 300 -128 154 -412 495 -631 757 -219 262 -401 479 -405 481 -5 2 -115 -32 -245 -75z\"></path><path d=\"M645 773 c-72 -92 -201 -257 -288 -368 -86 -110 -153 -201 -148 -203 6 -2 74 24 153 58 79 34 208 90 288 125 80 34 206 88 280 120 74 31 139 61 143 65 5 4 -42 70 -105 145 -62 76 -129 157 -148 181 -19 24 -37 43 -40 44 -4 0 -64 -75 -135 -167z\"></path></g></svg>'\n"
    "          + '<span style=\"display:flex;flex-direction:column;line-height:1.25;\"><strong style=\"font-size:12px;font-weight:700;color:#ffffff;\">Sign up with</strong><span style=\"font-size:11px;color:#d4d4d8;\">Natrium private email</span></span>';\n"
    "        el.addEventListener('click', function(e){\n"
    "          e.preventDefault(); e.stopPropagation();\n"
    "          try{ window.webkit.messageHandlers.zundAction.postMessage('open_url:https://natrium.sh'); }catch(err){}\n"
    "        }, true);\n"
    "      } else if(/ko-fi|buy me a|support/i.test(txt)){\n"
    "        el.dataset.zundCardPatched = '1';\n"
    "        el.style.cssText = 'display:flex;align-items:center;gap:10px;width:100%;padding:9px 10px;border-radius:10px;background:#0b0b0d;border:1px solid #2c2c2c;color:#ffffff;text-align:left;cursor:pointer;box-sizing:border-box;text-decoration:none;';\n"
    "        el.innerHTML = '<svg viewBox=\"0 0 24 24\" width=\"22\" height=\"22\" fill=\"#ffffff\" style=\"flex-shrink:0;\"><path d=\"M12 0C5.37 0 0 5.37 0 12c0 5.31 3.435 9.795 8.205 11.385.6.105.825-.255.825-.57 0-.285-.015-1.23-.015-2.235-3.015.555-3.795-.735-4.035-1.41-.135-.345-.72-1.41-1.23-1.695-.42-.225-1.02-.78-.015-.795.945-.015 1.62.87 1.845 1.23 1.08 1.815 2.805 1.305 3.495.99.105-.78.42-1.305.765-1.605-2.67-.3-5.46-1.335-5.46-5.925 0-1.305.465-2.385 1.23-3.225-.12-.3-.54-1.53.12-3.18 0 0 1.005-.315 3.3 1.23.96-.27 1.98-.405 3-.405s2.04.135 3 .405c2.295-1.56 3.3-1.23 3.3-1.23.66 1.65.24 2.88.12 3.18.765.84 1.23 1.905 1.23 3.225 0 4.605-2.805 5.625-5.475 5.925.435.375.81 1.095.81 2.22 0 1.605-.015 2.895-.015 3.3 0 .315.225.69.825.57A12.02 12.02 0 0 0 24 12c0-6.63-5.37-12-12-12z\"/></svg>'\n"
    "          + '<span style=\"display:flex;flex-direction:column;line-height:1.25;\"><strong style=\"font-size:12px;font-weight:700;color:#ffffff;\">GitHub Sponsor</strong><span style=\"font-size:11px;color:#d4d4d8;\">natriumtechnologies</span></span>';\n"
    "        el.addEventListener('click', function(e){\n"
    "          e.preventDefault(); e.stopPropagation();\n"
    "          try{ window.webkit.messageHandlers.zundAction.postMessage('open_url:https://github.com/sponsors/natriumtechnologies'); }catch(err){}\n"
    "        }, true);\n"
    "      } else if(/^updates$/i.test(txt.trim())){\n"
    "        el.dataset.zundCardPatched = '1';\n"
    "        el.addEventListener('click', function(e){\n"
    "          e.preventDefault(); e.stopPropagation();\n"
    "          openUpdateModal();\n"
    "        }, true);\n"
    "      }\n"
    "    }\n"
    "  }\n"
    "  function init(){\n"
    "    ensureDefaultTheme();\n"
    "    showSplash();\n"
    "    brand(document.body);\n"
    "    patchSidebarCards();\n"
    "    ensurePicker();\n"
    "    if(document.title && document.title.indexOf('VODKA') !== -1){\n"
    "      document.title = document.title.replace(/VODKA/g, 'Zünder Launcher');\n"
    "    }\n"
    "    var obs = new MutationObserver(function(muts){\n"
    "      for(var i=0;i<muts.length;i++){\n"
    "        var m = muts[i];\n"
    "        for(var j=0;j<m.addedNodes.length;j++){\n"
    "          brand(m.addedNodes[j]);\n"
    "        }\n"
    "      }\n"
    "      patchSidebarCards();\n"
    "      ensurePicker();\n"
    "    });\n"
    "    document.addEventListener('click', function(){ setTimeout(ensurePicker, 20); setTimeout(ensurePicker, 100); }, true);\n"
    "    if(document.body) obs.observe(document.body, {childList:true, subtree:true});\n"
    "  }\n"
    "  if(document.readyState === 'loading'){\n"
    "    document.addEventListener('DOMContentLoaded', init);\n"
    "  } else {\n"
    "    init();\n"
    "  }\n"
    "})();\n";

static void inject_into_ucm(void *ucm) {
    if (!ucm) return;
    fn_ucm_reg_msg_t reg_msg = (fn_ucm_reg_msg_t)dlsym(RTLD_DEFAULT, "webkit_user_content_manager_register_script_message_handler");
    fn_g_signal_connect_data_t sig_conn = (fn_g_signal_connect_data_t)dlsym(RTLD_DEFAULT, "g_signal_connect_data");
    if (reg_msg && sig_conn) {
        reg_msg(ucm, "zundBackend");
        sig_conn(ucm, "script-message-received::zundBackend", (void *)on_zund_backend, NULL, NULL, 0);
        reg_msg(ucm, "zundAction");
        sig_conn(ucm, "script-message-received::zundAction", (void *)on_zund_action, NULL, NULL, 0);
    }

    fn_script_new_t script_new = (fn_script_new_t)dlsym(RTLD_DEFAULT, "webkit_user_script_new");
    fn_ucm_add_script_t add_script = (fn_ucm_add_script_t)dlsym(RTLD_DEFAULT, "webkit_user_content_manager_add_script");
    fn_script_unref_t script_unref = (fn_script_unref_t)dlsym(RTLD_DEFAULT, "webkit_user_script_unref");
    if (script_new && add_script) {
        char cur[32];
        read_backend(cur, sizeof(cur));
        char env_buf[2048];
        read_env_text(env_buf, sizeof(env_buf));
        apply_env_text(env_buf);
        char esc_env[4096];
        size_t ei = 0;
        for (size_t i = 0; env_buf[i] && ei + 2 < sizeof(esc_env); i++) {
            if (env_buf[i] == '\n') { esc_env[ei++] = '\\'; esc_env[ei++] = 'n'; }
            else if (env_buf[i] == '\r') continue;
            else if (env_buf[i] == '\'' || env_buf[i] == '\\') { esc_env[ei++] = '\\'; esc_env[ei++] = env_buf[i]; }
            else esc_env[ei++] = env_buf[i];
        }
        esc_env[ei] = '\0';
        char init_js[4352];
        snprintf(init_js, sizeof(init_js), "window.__zundInitialBackend='%s';window.__zundInitialEnv='%s';", cur, esc_env);
        void *s0 = script_new(init_js, 0, 0, NULL, NULL);
        if (s0) {
            add_script(ucm, s0);
            if (script_unref) script_unref(s0);
        }
        void *s = script_new(ZUND_JS, 0, 1, NULL, NULL);
        if (s) {
            add_script(ucm, s);
            if (script_unref) script_unref(s);
        }
    }
}

void *webkit_user_content_manager_new(void) {
    fn_ucm_new_t real_fn = (fn_ucm_new_t)dlsym(RTLD_NEXT, "webkit_user_content_manager_new");
    void *ucm = real_fn ? real_fn() : NULL;
    inject_into_ucm(ucm);
    return ucm;
}

void *webkit_web_view_new_with_user_content_manager(void *ucm) {
    fn_wv_new_ucm_t real_fn = (fn_wv_new_ucm_t)dlsym(RTLD_NEXT, "webkit_web_view_new_with_user_content_manager");
    inject_into_ucm(ucm);
    void *wv = real_fn ? real_fn(ucm) : NULL;
    if (wv) g_webview = wv;
    return wv;
}

void webkit_web_view_load_uri(void *wv, const char *uri) {
    fn_wk_load_uri_t real_fn = (fn_wk_load_uri_t)dlsym(RTLD_NEXT, "webkit_web_view_load_uri");
    if (wv) g_webview = wv;
    if (real_fn) real_fn(wv, uri);
}

void *webkit_web_view_get_user_content_manager(void *wv) {
    fn_wk_get_ucm_t real_fn = (fn_wk_get_ucm_t)dlsym(RTLD_NEXT, "webkit_web_view_get_user_content_manager");
    if (wv) g_webview = wv;
    return real_fn ? real_fn(wv) : NULL;
}

void gtk_window_set_title(void *window, const char *title) {
    fn_gtk_set_title_t real_fn = (fn_gtk_set_title_t)dlsym(RTLD_NEXT, "gtk_window_set_title");
    if (!real_fn) return;
    if (title && strstr(title, "VODKA")) {
        real_fn(window, "Zünder Launcher");
    } else {
        real_fn(window, title);
    }
    const char *home = getenv("HOME");
    if (home) {
        char icon_path[512];
        snprintf(icon_path, sizeof(icon_path), "%s/.local/share/icons/hicolor/256x256/apps/zund-launcher.png", home);
        fn_gtk_set_icon_from_file_t set_icon = (fn_gtk_set_icon_from_file_t)dlsym(RTLD_DEFAULT, "gtk_window_set_icon_from_file");
        if (set_icon) {
            set_icon(window, icon_path, NULL);
        }
    }
}

void g_set_prgname(const char *prgname) {
    fn_g_set_prgname_t real_fn = (fn_g_set_prgname_t)dlsym(RTLD_NEXT, "g_set_prgname");
    if (!real_fn) return;
    if (prgname && strstr(prgname, "vodka")) {
        real_fn("zund-launcher");
    } else {
        real_fn(prgname);
    }
}
