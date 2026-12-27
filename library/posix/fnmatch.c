/*
 * $Id: fnmatch.c,v 1.0 2022-02-10 16:43:00 clib4devs Exp $
*/

/*
 * Function fnmatch() as specified in POSIX 1003.2-1992, section B.6.
 * Compares a filename or pathname to a pattern.
 */

#include <ctype.h>
#include <string.h>
#include <stdio.h>

#include "fnmatch.h"

#include "debug_headers.h"

#define EOS '\0'

#define RANGE_MATCH 1
#define RANGE_NOMATCH 0
#define RANGE_ERROR (-1)

static int rangematch(const char *pattern, char test, int flags, const char **newp);

static int fnmatch1(const char *pattern, const char *string, const char *stringstart, int flags);

int
fnmatch(const char *pattern, const char *string, int flags) {
    SHOWSTRING(pattern);
    SHOWSTRING(string);
    SHOWVALUE(flags);

    return fnmatch1(pattern, string, string, flags);
}

/* Is the character at string a period that only an explicit period in the
 * pattern may match: the first of the string or, with FNM_PATHNAME, the first
 * after a slash? */
static int
leading_period(const char *string, const char *stringstart, int flags) {
    return *string == '.' && (flags & FNM_PERIOD) &&
           (string == stringstart ||
            ((flags & FNM_PATHNAME) && *(string - 1) == '/'));
}

/* stringstart is the start of the whole string, also when a '*' calls this
 * for the rest of it: the rule for a leading period needs it. */
static int
fnmatch1(const char *pattern, const char *string, const char *stringstart, int flags) {
    const char *newp;
    char c, test;

    for (;;)
        switch (c = *pattern++) {
            case EOS:
                if ((flags & FNM_LEADING_DIR) && *string == '/')
                    return (0);
                return (*string == EOS ? 0 : FNM_NOMATCH);
            case '?':
                if (*string == EOS)
                    return (FNM_NOMATCH);
                if (*string == '/' && (flags & FNM_PATHNAME))
                    return (FNM_NOMATCH);
                if (leading_period(string, stringstart, flags))
                    return (FNM_NOMATCH);
                ++string;
                break;
            case '*':
                c = *pattern;
                /* Collapse multiple stars. */
                while (c == '*')
                    c = *++pattern;

                if (leading_period(string, stringstart, flags))
                    return (FNM_NOMATCH);

                /* Optimize for pattern with * at end or before /. */
                if (c == EOS) {
                    if (flags & FNM_PATHNAME)
                        return ((flags & FNM_LEADING_DIR) ||
                                strchr(string, '/') == NULL ?
                                0 : FNM_NOMATCH);
                    else
                        return (0);
                } else if (c == '/' && (flags & FNM_PATHNAME)) {
                    if ((string = strchr(string, '/')) == NULL)
                        return (FNM_NOMATCH);
                    break;
                }

                /* General case, use recursion. The flags stay as they are: a
                 * period after a later slash is still a leading one. */
                while ((test = *string) != EOS) {
                    if (!fnmatch1(pattern, string, stringstart, flags))
                        return (0);
                    if (test == '/' && (flags & FNM_PATHNAME))
                        break;
                    ++string;
                }
                return (FNM_NOMATCH);
            case '[':
                if (*string == EOS)
                    return (FNM_NOMATCH);
                if (*string == '/' && (flags & FNM_PATHNAME))
                    return (FNM_NOMATCH);
                if (leading_period(string, stringstart, flags))
                    return (FNM_NOMATCH);

                switch (rangematch(pattern, *string, flags, &newp)) {
                    case RANGE_ERROR:
                        /* No closing bracket: the '[' is an ordinary character. */
                        goto norm;
                    case RANGE_MATCH:
                        pattern = newp;
                        break;
                    default:
                        return (FNM_NOMATCH);
                }
                ++string;
                break;
            case '\\':
                if (!(flags & FNM_NOESCAPE)) {
                    if ((c = *pattern++) == EOS) {
                        c = '\\';
                        --pattern;
                    }
                }
                /* FALLTHROUGH */
            default:
            norm:
                if (c == *string);
                else if ((flags & FNM_CASEFOLD) &&
                         (tolower((unsigned char) c) ==
                          tolower((unsigned char) *string)));
                else if ((flags & FNM_PREFIX_DIRS) && *string == EOS &&
                         ((c == '/' && string != stringstart) ||
                          (string == stringstart + 1 && *stringstart == '/')))
                    return (0);
                else
                    return (FNM_NOMATCH);
                string++;
                break;
        }
    /* NOTREACHED */
}

/* Is ch in the character class named by the len characters at name, as in
 * "[:alpha:]"? Returns -1 for a name that is not a class. */
static int
in_class(const char *name, size_t len, int ch) {
    static const char *const names[] = {
        "alnum", "alpha", "blank", "cntrl", "digit", "graph",
        "lower", "print", "punct", "space", "upper", "xdigit"
    };
    size_t i;

    for (i = 0; i < sizeof(names) / sizeof(names[0]); i++) {
        if (strlen(names[i]) == len && strncmp(names[i], name, len) == 0)
            break;
    }

    switch (i) {
        case 0: return isalnum(ch) != 0;
        case 1: return isalpha(ch) != 0;
        case 2: return ch == ' ' || ch == '\t';
        case 3: return iscntrl(ch) != 0;
        case 4: return isdigit(ch) != 0;
        case 5: return isgraph(ch) != 0;
        case 6: return islower(ch) != 0;
        case 7: return isprint(ch) != 0;
        case 8: return ispunct(ch) != 0;
        case 9: return isspace(ch) != 0;
        case 10: return isupper(ch) != 0;
        case 11: return isxdigit(ch) != 0;
        default: return -1;
    }
}

/* Matches test against the bracket expression that starts at pattern, after
 * its '['. RANGE_MATCH stores where the pattern goes on after the ']';
 * RANGE_ERROR means that the expression has no closing bracket. */
static int
rangematch(const char *pattern, char test, int flags, const char **newp) {
    int negate, ok;
    char c, c2;
    int orig = (unsigned char) test;

    /*
     * A bracket expression starting with an unquoted circumflex
     * character produces unspecified results (IEEE 1003.2-1992,
     * 3.13.2).  This implementation treats it like '!', for
     * consistency with the regular expression syntax.
     * J.T. Conklin (conklin@ngai.kaleida.com)
     */
    if ((negate = (*pattern == '!' || *pattern == '^')))
        ++pattern;

    if (flags & FNM_CASEFOLD)
        test = tolower((unsigned char) test);

    /*
     * A right bracket that is the first in the list stands for itself
     * (POSIX XBD 9.3.5), so the end of the expression is looked for
     * only from the second character on.
     */
    ok = 0;
    c = *pattern++;
    do {
        if (c == '[' && *pattern == ':') {
            const char *end = strstr(pattern + 1, ":]");
            int in = -1;

            if (end != NULL) {
                const char *name = pattern + 1;
                size_t len = (size_t) (end - name);

                in = in_class(name, len, orig);
                if (in == 0 && (flags & FNM_CASEFOLD))
                    in = in_class(name, len, tolower(orig)) || in_class(name, len, toupper(orig));
            }
            if (in >= 0) {
                if (in)
                    ok = 1;
                pattern = end + 2;
                continue;
            }
            /* Not a class: the '[' is a character of the list. */
        }

        if (c == '\\' && !(flags & FNM_NOESCAPE))
            c = *pattern++;
        if (c == EOS)
            return (RANGE_ERROR);

        if (flags & FNM_CASEFOLD)
            c = tolower((unsigned char) c);

        if (*pattern == '-'
            && (c2 = *(pattern + 1)) != EOS && c2 != ']') {
            pattern += 2;
            if (c2 == '\\' && !(flags & FNM_NOESCAPE))
                c2 = *pattern++;
            if (c2 == EOS)
                return (RANGE_ERROR);

            if (flags & FNM_CASEFOLD)
                c2 = tolower((unsigned char) c2);

            if ((unsigned char) c <= (unsigned char) test &&
                (unsigned char) test <= (unsigned char) c2)
                ok = 1;
        } else if (c == test)
            ok = 1;
    } while ((c = *pattern++) != ']');

    *newp = pattern;
    return (ok == negate ? RANGE_NOMATCH : RANGE_MATCH);
}
