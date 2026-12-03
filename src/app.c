/* The Workshop's screens. The work itself (git, make, copying into the
 * launcher) is done by the shell scripts in scripts/, which this runs in the
 * background while it shows their output. They leave what they found under
 * ~/.workshop, which this reads back when they finish. */
#define _DEFAULT_SOURCE
#include "app.h"

#include <errno.h>
#include <fcntl.h>
#include <limits.h>
#include <signal.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <sys/wait.h>
#include <unistd.h>

#include "gfx.h"
#include "plat.h"

#define MAX_APPS 24
#define MAX_BRANCHES 24
#define LOG_LINES 13
#define LOG_W 52

typedef struct {
    char id[32], repo[160], pkg[32], name[40];
    char def[64];                 /* default branch */
    char branch[MAX_BRANCHES][64];
    char sha[MAX_BRANCHES][8];
    int n_branches;
    char version[24];             /* from the repository's app-builder.json */
    char store[24];               /* in the official store: "-" none, "?" unknown */
    char in_branch[64], in_sha[8], in_date[16]; /* installed, if in_sha[0] */
} App;

enum { S_LIST, S_APP, S_BRANCH, S_RUN };

static App apps[MAX_APPS];
static int n_apps, sel, bsel, state = S_LIST, running = 1, tick;
static char home[PATH_MAX], scripts[PATH_MAX];

/* the script being run */
static pid_t job_pid;
static int job_fd = -1, job_status = -1, job_back; /* job_back: screen after */
static char job_title[64];
static char log_lines[LOG_LINES][LOG_W + 1];
static int log_n;
static char partial[256];
static int partial_n;

#define C_BG RGB(22, 28, 48)
#define C_BAR RGB(44, 70, 130)
#define C_SEL RGB(56, 96, 170)
#define C_TEXT RGB(236, 238, 245)
#define C_DIM RGB(150, 160, 185)
#define C_YELLOW RGB(255, 214, 64)
#define C_GREEN RGB(110, 210, 110)
#define C_RED RGB(240, 100, 90)
#define C_ORANGE RGB(245, 160, 60)

/* ---- reading what the scripts left ---- */

/* Copy as much of src as fits in dst (n bytes, n > 0). */
static void copy(char *dst, const char *src, size_t n)
{
    size_t l = strlen(src);
    if (l >= n)
        l = n - 1;
    memmove(dst, src, l);
    dst[l] = 0;
}

static void read_line(const char *path, char *out, size_t n)
{
    FILE *f = fopen(path, "r");

    out[0] = 0;
    if (!f)
        return;
    if (fgets(out, (int)n, f))
        out[strcspn(out, "\r\n")] = 0;
    fclose(f);
}

static void load_app(App *a)
{
    char p[PATH_MAX + 64], line[160];
    FILE *f;

    snprintf(p, sizeof p, "%s/remote/%s.default", home, a->id);
    read_line(p, a->def, sizeof a->def);
    snprintf(p, sizeof p, "%s/remote/%s.version", home, a->id);
    read_line(p, a->version, sizeof a->version);
    snprintf(p, sizeof p, "%s/store/%s", home, a->id);
    read_line(p, a->store, sizeof a->store);

    a->n_branches = 0;
    snprintf(p, sizeof p, "%s/remote/%s.branches", home, a->id);
    if ((f = fopen(p, "r")) != NULL) {
        while (a->n_branches < MAX_BRANCHES && fgets(line, sizeof line, f)) {
            char b[64], s[48];
            if (sscanf(line, "%63s %47s", b, s) != 2)
                continue;
            /* the default branch first */
            int at = strcmp(b, a->def) ? a->n_branches : 0;
            if (at == 0 && a->n_branches) {
                memmove(a->branch + 1, a->branch, sizeof a->branch[0] * (size_t)a->n_branches);
                memmove(a->sha + 1, a->sha, sizeof a->sha[0] * (size_t)a->n_branches);
            }
            snprintf(a->branch[at], sizeof a->branch[at], "%s", b);
            snprintf(a->sha[at], sizeof a->sha[at], "%.7s", s);
            a->n_branches++;
        }
        fclose(f);
    }

    a->in_sha[0] = a->in_branch[0] = a->in_date[0] = 0;
    snprintf(p, sizeof p, "%s/installed/%s", home, a->id);
    read_line(p, line, sizeof line);
    if (sscanf(line, "%63s %7s %15s", a->in_branch, a->in_sha, a->in_date) < 2)
        a->in_sha[0] = 0;
}

static void load_all(void)
{
    char p[PATH_MAX + 16], line[256];
    FILE *f;

    snprintf(p, sizeof p, "%s/apps.txt", home);
    n_apps = 0;
    if (!(f = fopen(p, "r")))
        return;
    while (n_apps < MAX_APPS && fgets(line, sizeof line, f)) {
        App *a = &apps[n_apps];
        int used = 0;
        char *s = line;

        while (*s == ' ' || *s == '\t')
            s++;
        if (*s == '#' || *s == '\n' || !*s)
            continue;
        memset(a, 0, sizeof *a);
        if (sscanf(s, "%31s %159s %31s %n", a->id, a->repo, a->pkg, &used) < 3)
            continue;
        copy(a->name, s + used, sizeof a->name);
        a->name[strcspn(a->name, "\r\n")] = 0;
        if (!a->name[0])
            copy(a->name, a->id, sizeof a->name);
        load_app(a);
        n_apps++;
    }
    fclose(f);
    if (sel >= n_apps)
        sel = n_apps ? n_apps - 1 : 0;
}

/* The newest commit of the branch that is installed, or "" if unknown. */
static const char *latest_of(const App *a, const char *branch)
{
    for (int i = 0; i < a->n_branches; i++)
        if (!strcmp(a->branch[i], branch))
            return a->sha[i];
    return "";
}

static int has_update(const App *a)
{
    const char *l;

    if (!a->in_sha[0])
        return 0;
    l = latest_of(a, a->in_branch);
    return l[0] && strcmp(l, a->in_sha);
}

/* ---- running a script ---- */

static void log_add(const char *s)
{
    if (log_n == LOG_LINES) {
        memmove(log_lines[0], log_lines[1], sizeof log_lines[0] * (LOG_LINES - 1));
        log_n--;
    }
    copy(log_lines[log_n++], s, LOG_W + 1);
}

static void run(const char *title, int back, const char *script,
                const char *arg1, const char *arg2)
{
    char path[PATH_MAX + 32];
    int p[2];

    if (job_fd >= 0 || pipe(p) < 0)
        return;
    snprintf(path, sizeof path, "%s/%s", scripts, script);
    job_pid = fork();
    if (job_pid == 0) {
        dup2(p[1], 1);
        dup2(p[1], 2);
        for (int fd = 3; fd < 256; fd++)
            close(fd);
        setsid(); /* so a stop reaches git and make too */
        execl(path, script, arg1, arg2, (char *)NULL);
        printf("COULD NOT RUN %s\n", path);
        _exit(127);
    }
    close(p[1]);
    if (job_pid < 0) {
        close(p[0]);
        return;
    }
    job_fd = p[0];
    fcntl(job_fd, F_SETFL, O_NONBLOCK);
    job_status = -1;
    job_back = back;
    log_n = partial_n = 0;
    snprintf(job_title, sizeof job_title, "%s", title);
    state = S_RUN;
}

static void pump_job(void)
{
    char buf[512];
    ssize_t n;

    if (job_fd < 0)
        return;
    while ((n = read(job_fd, buf, sizeof buf)) > 0) {
        for (ssize_t i = 0; i < n; i++) {
            char c = buf[i];
            if (c == '\n' || c == '\r' || partial_n == (int)sizeof partial - 1) {
                partial[partial_n] = 0;
                if (partial_n)
                    log_add(partial);
                partial_n = 0;
            } else if (c == '\t') {
                partial[partial_n++] = ' ';
            } else if ((unsigned char)c >= 32) {
                partial[partial_n++] = c;
            }
        }
    }
    if (n == 0 || (n < 0 && errno != EAGAIN && errno != EINTR)) {
        int st = 0;
        close(job_fd);
        job_fd = -1;
        waitpid(job_pid, &st, 0);
        job_status = WIFEXITED(st) ? WEXITSTATUS(st) : 1;
        if (partial_n) {
            partial[partial_n] = 0;
            log_add(partial);
        }
        load_all();
    }
}

static void stop_job(void)
{
    if (job_fd >= 0 && job_pid > 0)
        kill(-job_pid, SIGTERM);
}

/* ---- flow ---- */

static void find_scripts(void)
{
    char exe[PATH_MAX], *slash, test[PATH_MAX + 32];
    ssize_t n = readlink("/proc/self/exe", exe, sizeof exe - 1);
    const char *e = getenv("WORKSHOP_SCRIPTS");

    if (e && *e) {
        snprintf(scripts, sizeof scripts, "%s", e);
        return;
    }
    if (n <= 0) {
        snprintf(scripts, sizeof scripts, "scripts");
        return;
    }
    exe[n] = 0;
    if ((slash = strrchr(exe, '/')) != NULL)
        *slash = 0;
    /* run from the source folder, or installed in the launcher */
    snprintf(test, sizeof test, "%s/scripts/ws-sync", exe);
    if (access(test, X_OK) == 0)
        snprintf(scripts, sizeof scripts, "%.*s/scripts", PATH_MAX - 16, exe);
    else
        snprintf(scripts, sizeof scripts, "%.*s/../lib/workshop", PATH_MAX - 20, exe);
}

void app_init(void)
{
    const char *e = getenv("WORKSHOP_HOME"), *h = getenv("HOME");

    if (e && *e)
        snprintf(home, sizeof home, "%s", e);
    else
        snprintf(home, sizeof home, "%s/.workshop", h ? h : ".");
    find_scripts();
    signal(SIGPIPE, SIG_IGN);
    load_all();
    run("CHECKING FOR UPDATES", S_LIST, "ws-sync", NULL, NULL);
}

int app_running(void) { return running; }

static void install(App *a, const char *branch)
{
    char t[64];
    snprintf(t, sizeof t, "INSTALLING %s", a->name);
    run(t, S_APP, "ws-install", a->id, branch);
}

void app_key(int k)
{
    App *a = n_apps ? &apps[sel] : NULL;

    if (k == K_QUIT) {
        stop_job();
        running = 0;
        return;
    }
    switch (state) {
    case S_LIST:
        if (k == K_ESC)
            running = 0;
        else if (k == K_UP && sel > 0)
            sel--;
        else if (k == K_DOWN && sel < n_apps - 1)
            sel++;
        else if (k >= '1' && k <= '9' && k - '1' < n_apps)
            sel = k - '1', state = S_APP;
        else if (k == K_ENTER && a)
            state = S_APP;
        else if (k == 'S')
            run("CHECKING FOR UPDATES", S_LIST, "ws-sync", NULL, NULL);
        break;
    case S_APP:
        if (k == K_ESC || k == K_BACK)
            state = S_LIST;
        else if (k == K_ENTER && a)
            install(a, a->in_sha[0] ? a->in_branch : a->def[0] ? a->def : "main");
        else if (k == 'B' && a && a->n_branches) {
            bsel = 0;
            for (int i = 0; i < a->n_branches; i++)
                if (!strcmp(a->branch[i], a->in_branch))
                    bsel = i;
            state = S_BRANCH;
        } else if (k == 'D' && a && a->in_sha[0]) {
            char t[64];
            snprintf(t, sizeof t, "REMOVING %s", a->name);
            run(t, S_APP, "ws-remove", a->id, NULL);
        } else if (k == 'S')
            run("CHECKING FOR UPDATES", S_APP, "ws-sync", NULL, NULL);
        break;
    case S_BRANCH:
        if (k == K_ESC || k == K_BACK)
            state = S_APP;
        else if (k == K_UP && bsel > 0)
            bsel--;
        else if (k == K_DOWN && a && bsel < a->n_branches - 1)
            bsel++;
        else if (k == K_ENTER && a)
            install(a, a->branch[bsel]);
        break;
    case S_RUN:
        if (job_fd >= 0) {
            if (k == K_ESC)
                stop_job();
        } else if (k == K_ENTER || k == K_ESC || k == ' ')
            state = job_back;
        break;
    }
}

void app_update(void)
{
    tick++;
    pump_job();
    /* a finished check for updates needs no reading: go straight back */
    if (state == S_RUN && job_fd < 0 && job_status == 0 &&
        !strcmp(job_title, "CHECKING FOR UPDATES"))
        state = job_back;
}

/* ---- drawing ---- */

static void header(const char *title, const char *right)
{
    gfx_rect(0, 0, SW, 15, C_BAR);
    gfx_text(5, 4, title, C_YELLOW, 1);
    gfx_text(SW - 5 - gfx_textw(right, 1), 4, right, C_TEXT, 1);
}

static void footer(const char *s)
{
    gfx_rect(0, SH - 13, SW, 13, C_BAR);
    gfx_text(5, SH - 10, s, C_TEXT, 1);
}

/* What one app is up to, as a short badge and its colour. */
static const char *badge(const App *a, uint16_t *c)
{
    if (!a->in_sha[0]) {
        *c = C_DIM;
        return "NOT INSTALLED";
    }
    if (has_update(a)) {
        *c = C_ORANGE;
        return "UPDATE";
    }
    *c = C_GREEN;
    return "UP TO DATE";
}

static void render_list(void)
{
    int rows = 5, top = sel >= rows ? sel - rows + 1 : 0;

    gfx_clear(C_BG);
    header("WORKSHOP", "OUR OWN APPS");
    if (!n_apps)
        gfx_text_center(SW / 2, 70, "NO APP LIST YET: PRESS S", C_TEXT, 1);
    for (int r = 0; r < rows && top + r < n_apps; r++) {
        const App *a = &apps[top + r];
        int y = 18 + r * 28, i = top + r;
        uint16_t c;
        const char *b = badge(a, &c);
        char line[64];

        if (i == sel)
            gfx_rect(0, y - 1, SW, 27, C_SEL);
        snprintf(line, sizeof line, "%d", i + 1);
        gfx_text(5, y + 3, line, C_DIM, 2);
        gfx_text(22, y + 1, a->name, C_TEXT, 2);
        gfx_text(SW - 5 - gfx_textw(b, 1), y + 4, b, c, 1);
        if (a->in_sha[0])
            snprintf(line, sizeof line, "HERE: %.12s %s", a->in_branch, a->in_sha);
        else
            snprintf(line, sizeof line, "HERE: -");
        gfx_text(22, y + 17, line, C_DIM, 1);
        snprintf(line, sizeof line, "STORE: %s",
                 !a->pkg[0] || !strcmp(a->pkg, "-") ? "NOT LISTED"
                 : !strcmp(a->store, "-")           ? "NOT YET"
                 : !strcmp(a->store, "?") || !a->store[0] ? "?"
                                                          : a->store);
        gfx_text(SW - 5 - gfx_textw(line, 1), y + 17, line, C_DIM, 1);
    }
    footer("ENTER: OPEN   S: CHECK   FN+F/X: UP/DOWN");
}

static void kv(int y, const char *k, const char *v, uint16_t c)
{
    gfx_text(8, y, k, C_DIM, 1);
    gfx_text(92, y, v, c, 1);
}

static void render_app(void)
{
    const App *a = &apps[sel];
    char v[80];
    uint16_t c;
    const char *b = badge(a, &c);
    const char *def = a->def[0] ? a->def : "main";
    const char *latest = latest_of(a, def);

    gfx_clear(C_BG);
    header(a->name, b);
    gfx_text(SW - 5 - gfx_textw(b, 1), 4, b, c, 1);

    kv(22, "SOURCE", a->repo + (strncmp(a->repo, "https://", 8) ? 0 : 8), C_TEXT);
    snprintf(v, sizeof v, "%.30s %s", def, latest[0] ? latest : "?");
    kv(36, "NEWEST", v, C_TEXT);
    if (a->in_sha[0]) {
        snprintf(v, sizeof v, "%.20s %s %s", a->in_branch, a->in_sha, a->in_date);
        kv(50, "ON DEVICE", v, has_update(a) ? C_ORANGE : C_GREEN);
    } else
        kv(50, "ON DEVICE", "NOT INSTALLED", C_DIM);
    kv(64, "VERSION", a->version[0] && strcmp(a->version, "-") ? a->version
                                                                : "NOT GIVEN",
       C_TEXT);

    if (!a->pkg[0] || !strcmp(a->pkg, "-"))
        kv(78, "APP STORE", "NOT LISTED", C_DIM);
    else if (!strcmp(a->store, "-"))
        kv(78, "APP STORE", "NOT PUBLISHED YET", C_ORANGE);
    else if (!strcmp(a->store, "?") || !a->store[0])
        kv(78, "APP STORE", "COULD NOT CHECK", C_DIM);
    else {
        int same = !strcmp(a->store, a->version);
        snprintf(v, sizeof v, "%s%s", a->store, same ? "  (SAME)" : "  (BEHIND)");
        kv(78, "APP STORE", a->version[0] && strcmp(a->version, "-") ? v : a->store,
           same ? C_GREEN : C_ORANGE);
    }
    snprintf(v, sizeof v, "%d", a->n_branches);
    kv(92, "BRANCHES", v, C_TEXT);

    gfx_text(8, 112, a->in_sha[0] ? (has_update(a) ? "ENTER: UPDATE" : "ENTER: REINSTALL")
                                  : "ENTER: INSTALL",
             C_YELLOW, 2);
    footer(a->in_sha[0] ? "B: TRY A BRANCH   D: REMOVE   ESC: BACK"
                        : "B: TRY A BRANCH   ESC: BACK");
}

static void render_branch(void)
{
    const App *a = &apps[sel];
    int rows = 9, top = bsel >= rows ? bsel - rows + 1 : 0;

    gfx_clear(C_BG);
    header(a->name, "WHICH BRANCH?");
    for (int r = 0; r < rows && top + r < a->n_branches; r++) {
        int i = top + r, y = 19 + r * 15;
        char line[80];
        if (i == bsel)
            gfx_rect(0, y - 3, SW, 14, C_SEL);
        snprintf(line, sizeof line, "%.40s", a->branch[i]);
        gfx_text(8, y, line, C_TEXT, 1);
        snprintf(line, sizeof line, "%s%s%s", a->sha[i],
                 !strcmp(a->branch[i], a->def) ? " DEFAULT" : "",
                 !strcmp(a->branch[i], a->in_branch) && a->in_sha[0] ? " HERE" : "");
        gfx_text(SW - 8 - gfx_textw(line, 1), y, line, C_DIM, 1);
    }
    footer("ENTER: INSTALL THIS ONE   ESC: BACK");
}

static void render_run(void)
{
    gfx_clear(C_BG);
    header(job_title, job_fd >= 0 ? (tick / 8) % 2 ? "WORKING.." : "WORKING."
                      : job_status == 0 ? "DONE" : "FAILED");
    for (int i = 0; i < log_n; i++)
        gfx_text(5, 19 + i * 10, log_lines[i], C_TEXT, 1);
    if (job_fd >= 0)
        footer("ESC: STOP");
    else if (job_status == 0)
        footer("DONE.  ENTER: OK");
    else
        footer("FAILED.  ENTER: OK");
}

void app_render(void)
{
    gfx_noclip();
    switch (state) {
    case S_LIST: render_list(); break;
    case S_APP: render_app(); break;
    case S_BRANCH: render_branch(); break;
    case S_RUN: render_run(); break;
    }
}
