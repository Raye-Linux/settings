/* Starts session-guard-script. For PAM it starts with a clean environment:
 * the few variables the script needs and a fixed PATH. Linked statically. */
#include <string.h>
#include <unistd.h>

#ifndef GUARD_SCRIPT
#define GUARD_SCRIPT "/usr/libexec/raye-settings/session-guard-script"
#endif

static const char *const kept[] = {
    "PAM_TYPE", "PAM_SERVICE", "PAM_USER", "XDG_SESSION_TYPE", "XDG_SESSION_DESKTOP", "DESKTOP_SESSION",
};
#define KEPT (sizeof kept / sizeof *kept)

/* pam_exec puts its own PAM_ variables last */
static char *last_value(char **env, const char *name)
{
    const size_t length = strlen(name);
    char *found = NULL;
    for (; *env; ++env) {
        if (strncmp(*env, name, length) == 0 && (*env)[length] == '=')
            found = *env;
    }
    return found;
}

int main(int argc, char **argv, char **env)
{
    static char script[] = GUARD_SCRIPT;
    static char path[] = "PATH=/usr/sbin:/usr/bin:/sbin:/bin";
    static char sh[] = "/bin/sh";
    char *what = argc > 1 ? argv[1] : (char *)"";
    char *args[] = {sh, script, what, NULL};
    char *clean[KEPT + 2] = {path};

    if (strcmp(what, "pam") != 0) {
        execve(sh, args, env);
        return 0;
    }
    size_t n = 1;
    for (size_t i = 0; i < KEPT; ++i) {
        char *entry = last_value(env, kept[i]);
        if (entry)
            clean[n++] = entry;
    }
    execve(sh, args, clean);
    return 0; /* a sign-in never fails because of this */
}
