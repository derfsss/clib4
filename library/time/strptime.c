/*
 * $Id: time_strptime.c,v 1.0 2021-02-03 17:48:06 clib4devs Exp $
*/

#ifndef _TIME_HEADERS_H
#include "time_headers.h"
#endif /* _TIME_HEADERS_H */

#ifndef _LOCALE_HEADERS_H
#include "locale_headers.h"
#endif /* _LOCALE_HEADERS_H */

static const char *abb_weekdays[] = {
    "Sun",
    "Mon",
    "Tue",
    "Wed",
    "Thu",
    "Fri",
    "Sat",
    NULL};

static const char *full_weekdays[] = {
    "Sunday",
    "Monday",
    "Tuesday",
    "Wednesday",
    "Thursday",
    "Friday",
    "Saturday",
    NULL};

static const char *abb_month[] = {
    "Jan",
    "Feb",
    "Mar",
    "Apr",
    "May",
    "Jun",
    "Jul",
    "Aug",
    "Sep",
    "Oct",
    "Nov",
    "Dec",
    NULL};

static const char *full_month[] = {
    "January",
    "February",
    "March",
    "April",
    "May",
    "June",
    "July",
    "August",
    "September",
    "October",
    "November",
    "December",
    NULL,
};

static const char *ampm[] = {
    "am",
    "pm",
    NULL};

/*
 * tm_year is relative this year 
 */
#define TM_YEAR_BASE (1900u)

/*
 * Return TRUE iff `year' was a leap year.
 * Needed for strptime.
 */
static int
is_leap_year(int year)
{
    return (year % 4) == 0 && ((year % 100) != 0 || (year % 400) == 0);
}

/* Needed for strptime. */
static int
match_string(const char **buf, const char **strs)
{
    int i = 0;

    for (i = 0; strs[i] != NULL; ++i)
    {
        int len = strlen(strs[i]);

        if (strncasecmp(*buf, strs[i], len) == 0)
        {
            *buf += len;
            return i;
        }
    }
    return -1;
}

/*
 * A number of at most `digits' digits, which is what a field holds: in
 * "20261219" with "%Y%m%d" the year is the first four of them. White space
 * in front of the number is skipped. `*end' is `buf' if there is no digit.
 */
static int
field_number(const char *buf, char **end, int digits)
{
    const char *p = buf;
    int value = 0;
    int n = 0;

    while (isspace((unsigned char)*p))
        ++p;

    while (n < digits && *p >= '0' && *p <= '9')
    {
        value = value * 10 + (*p - '0');
        ++p;
        ++n;
    }

    *end = (char *)((n > 0) ? p : buf);

    return value;
}

/* The day of the week of 1 January of `year' (0 is Sunday). */
static int
first_day(int year)
{
    int ret = 4;

    for (; year > 1970; --year)
        ret = (ret + 365 + (is_leap_year(year - 1) ? 1 : 0)) % 7;
    return ret;
}

/*
 * Set `timeptr' given `wnum' (week number [0, 53])
 * Needed for strptime
 */

static void
set_week_number_sun(struct tm *timeptr, int wnum)
{
    int fday = first_day(timeptr->tm_year + TM_YEAR_BASE);

    timeptr->tm_yday = wnum * 7 + timeptr->tm_wday - fday;
    if (timeptr->tm_yday < 0)
    {
        timeptr->tm_wday = fday;
        timeptr->tm_yday = 0;
    }
}

/*
 * Set `timeptr' given `wnum' (week number [0, 53])
 * Needed for strptime
 */

static void
set_week_number_mon(struct tm *timeptr, int wnum)
{
    int fday = (first_day(timeptr->tm_year + TM_YEAR_BASE) + 6) % 7;

    timeptr->tm_yday = wnum * 7 + (timeptr->tm_wday + 6) % 7 - fday;
    if (timeptr->tm_yday < 0)
    {
        timeptr->tm_wday = (fday + 1) % 7;
        timeptr->tm_yday = 0;
    }
}

/*
 * Set `timeptr' given `wnum' (week number [0, 53])
 * Needed for strptime
 */
static void
set_week_number_mon4(struct tm *timeptr, int wnum)
{
    int fday = (first_day(timeptr->tm_year + TM_YEAR_BASE) + 6) % 7;
    int offset = 0;

    if (fday < 4)
        offset += 7;

    timeptr->tm_yday = offset + (wnum - 1) * 7 + timeptr->tm_wday - fday;
    if (timeptr->tm_yday < 0)
    {
        timeptr->tm_wday = fday;
        timeptr->tm_yday = 0;
    }
}

char *
strptime(const char *buf, const char *fmt, struct tm *timeptr)
{
    char c;

    for (; (c = *fmt) != '\0'; ++fmt)
    {
        char *s;
        int ret;

        if (isspace(c))
        {
            while (isspace(*buf))
                ++buf;
        }
        else if (c == '%' && fmt[1] != '\0')
        {
            c = *++fmt;
            if (c == 'E' || c == 'O')
                c = *++fmt;
            switch (c)
            {
            case 'A':
                ret = match_string(&buf, full_weekdays);
                if (ret < 0)
                    return NULL;
                timeptr->tm_wday = ret;
                break;
            case 'a':
                ret = match_string(&buf, abb_weekdays);
                if (ret < 0)
                    return NULL;
                timeptr->tm_wday = ret;
                break;
            case 'B':
                ret = match_string(&buf, full_month);
                if (ret < 0)
                    return NULL;
                timeptr->tm_mon = ret;
                break;
            case 'b':
            case 'h':
                ret = match_string(&buf, abb_month);
                if (ret < 0)
                    return NULL;
                timeptr->tm_mon = ret;
                break;
            case 'C':
                ret = field_number(buf, &s, 2);
                if (s == buf)
                    return NULL;
                timeptr->tm_year = (ret * 100) - TM_YEAR_BASE;
                buf = s;
                break;
            case 'c': /* %a %b %e %H:%M:%S %Y */
                s = strptime(buf, "%a %b %e %H:%M:%S %Y", timeptr);
                if (s == NULL)
                    return NULL;
                buf = s;
                break;
            case 'D': /* %m/%d/%y */
                s = strptime(buf, "%m/%d/%y", timeptr);
                if (s == NULL)
                    return NULL;
                buf = s;
                break;
            case 'd':
            case 'e':
                ret = field_number(buf, &s, 2);
                if (s == buf)
                    return NULL;
                timeptr->tm_mday = ret;
                buf = s;
                break;
            case 'H':
            case 'k':
                ret = field_number(buf, &s, 2);
                if (s == buf)
                    return NULL;
                timeptr->tm_hour = ret;
                buf = s;
                break;
            case 'I':
            case 'l':
                ret = field_number(buf, &s, 2);
                if (s == buf)
                    return NULL;
                if (ret == 12)
                    timeptr->tm_hour = 0;
                else
                    timeptr->tm_hour = ret;
                buf = s;
                break;
            case 'j':
                ret = field_number(buf, &s, 3);
                if (s == buf)
                    return NULL;
                timeptr->tm_yday = ret - 1;
                buf = s;
                break;
            case 'm':
                ret = field_number(buf, &s, 2);
                if (s == buf)
                    return NULL;
                timeptr->tm_mon = ret - 1;
                buf = s;
                break;
            case 'M':
                ret = field_number(buf, &s, 2);
                if (s == buf)
                    return NULL;
                timeptr->tm_min = ret;
                buf = s;
                break;
            case 'n':
                if (*buf == '\n')
                    ++buf;
                else
                    return NULL;
                break;
            case 'p':
                ret = match_string(&buf, ampm);
                if (ret < 0)
                    return NULL;
                /* %I has made 0 of 12. "pm" is the second half of the day; "am"
                   leaves the hour as it is. */
                if (ret == 1 && timeptr->tm_hour < 12)
                    timeptr->tm_hour += 12;
                break;
            case 'r': /* %I:%M:%S %p */
                s = strptime(buf, "%I:%M:%S %p", timeptr);
                if (s == NULL)
                    return NULL;
                buf = s;
                break;
            case 'R': /* %H:%M */
                s = strptime(buf, "%H:%M", timeptr);
                if (s == NULL)
                    return NULL;
                buf = s;
                break;
            case 'S':
                ret = field_number(buf, &s, 2);
                if (s == buf)
                    return NULL;
                timeptr->tm_sec = ret;
                buf = s;
                break;
            case 't':
                if (*buf == '\t')
                    ++buf;
                else
                    return NULL;
                break;
            case 'T': /* %H:%M:%S */
            case 'X':
                s = strptime(buf, "%H:%M:%S", timeptr);
                if (s == NULL)
                    return NULL;
                buf = s;
                break;
            case 'u':
                ret = field_number(buf, &s, 1);
                if (s == buf)
                    return NULL;
                /* 1 is Monday and 7 is Sunday; tm_wday has 0 for Sunday. */
                if (ret < 1 || ret > 7)
                    return NULL;
                timeptr->tm_wday = ret % 7;
                buf = s;
                break;
            case 'w':
                ret = field_number(buf, &s, 1);
                if (s == buf)
                    return NULL;
                timeptr->tm_wday = ret;
                buf = s;
                break;
            case 'U':
                ret = field_number(buf, &s, 2);
                if (s == buf)
                    return NULL;
                set_week_number_sun(timeptr, ret);
                buf = s;
                break;
            case 'V':
                ret = field_number(buf, &s, 2);
                if (s == buf)
                    return NULL;
                set_week_number_mon4(timeptr, ret);
                buf = s;
                break;
            case 'W':
                ret = field_number(buf, &s, 2);
                if (s == buf)
                    return NULL;
                set_week_number_mon(timeptr, ret);
                buf = s;
                break;
            case 'x':
                s = strptime(buf, "%m/%d/%y", timeptr);
                if (s == NULL)
                    return NULL;
                buf = s;
                break;
            case 'y':
                ret = field_number(buf, &s, 2);
                if (s == buf)
                    return NULL;
                /* 69 to 99 are 1969 to 1999, 00 to 68 are 2000 to 2068. */
                if (ret < 69)
                    timeptr->tm_year = 100 + ret;
                else
                    timeptr->tm_year = ret;
                buf = s;
                break;
            case 'Y':
                ret = field_number(buf, &s, 4);
                if (s == buf)
                    return NULL;
                timeptr->tm_year = ret - TM_YEAR_BASE;
                buf = s;
                break;
            case 'Z':
                /* The name of a time zone is skipped: it sets nothing. */
                while (isalpha((unsigned char)*buf))
                    ++buf;
                break;
            case '\0':
                --fmt;
            /* FALLTHROUGH */
            case '%':
                if (*buf == '%')
                    ++buf;
                else
                    return NULL;
                break;
            default:
                if (*buf == '%' || *++buf == c)
                    ++buf;
                else
                    return NULL;
                break;
            }
        }
        else
        {
            if (*buf == c)
                ++buf;
            else
                return NULL;
        }
    }
    return (char *)buf;
}
