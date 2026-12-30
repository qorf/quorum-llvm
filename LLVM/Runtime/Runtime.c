/*
    The functions that a compiled Quorum program calls. Each is written once
    here and compiled for every platform.
*/

/* Declared by hand, so that no platform's C headers are needed. */
int printf(const char *format, ...);
int snprintf(char *text, __SIZE_TYPE__ size, const char *format, ...);
double strtod(const char *text, char **end);

/* A number never needs more than 17 digits to be told apart from others. */
#define MOST_DIGITS 17
/* Java always writes at least two, such as 5.0. */
#define FEWEST_DIGITS 2
/* Room for the longest number C or Quorum writes, and to spare. */
#define TEXT_SIZE 64
/* Numbers from the smallest up to, but not including, the largest are written
   out in full. Others are written with an exponent, such as 1.0E10. */
#define SMALLEST_PLAIN_NUMBER 0.001
#define LARGEST_PLAIN_NUMBER 10000000.0

/* The digits of a number that isn't negative. The first digit is worth
   10 to the power of the exponent, so 120.0 has digits 12 and exponent 2. */
typedef struct {
    char digits[MOST_DIGITS];
    int count;
    int exponent;
} Digits;

/* Adds one to the last digit of a number such as 1.29e+02, giving 1.30e+02.
   Returns 0 if every digit is a 9. */
static int RaiseLastDigit(char *written, int count) {
    /* The point is after the first digit, so the last is at "count". */
    for (int i = count; i >= 0; i--) {
        if (written[i] == '.') {
            continue;
        }
        if (written[i] != '9') {
            written[i]++;
            return 1;
        }
        written[i] = '0';
    }
    return 0;
}

/* Finds the fewest digits that read back as exactly the same number. */
static Digits FindShortestDigits(double value) {
    char written[TEXT_SIZE];
    int count = FEWEST_DIGITS;
    while (1) {
        snprintf(written, sizeof(written), "%.*e", count - 1, value);
        if (count == MOST_DIGITS || strtod(written, 0) == value) {
            break;
        }
        /* The nearest number with this many digits can be just too low to
           read back, when the next one up isn't. */
        if (RaiseLastDigit(written, count) && strtod(written, 0) == value) {
            break;
        }
        count++;
    }

    Digits result;
    result.digits[0] = written[0];
    for (int i = 1; i < count; i++) {
        result.digits[i] = written[i + 1];
    }
    result.count = count;
    /* The exponent comes after the digits, the point and the e. */
    result.exponent = (int) strtod(written + count + 2, 0);
    while (result.count > 1 && result.digits[result.count - 1] == '0') {
        result.count--;
    }
    return result;
}

/* Writes digits out in full, with at least one on each side of the point.
   Returns where the text ends. */
static char *WriteDigits(char *text, Digits number) {
    int first = number.exponent > 0 ? number.exponent : 0;
    int last = number.exponent - number.count + 1;
    if (last > -1) {
        last = -1;
    }
    for (int power = first; power >= last; power--) {
        if (power == -1) {
            *text++ = '.';
        }
        int i = number.exponent - power;
        *text++ = i >= 0 && i < number.count ? number.digits[i] : '0';
    }
    return text;
}

/* Outputs an integer and ends the line. */
void Quorum_Output_Integer(int value) {
    printf("%d\n", value);
}

/* Outputs true or false and ends the line. */
void Quorum_Output_Boolean(_Bool value) {
    printf("%s\n", value ? "true" : "false");
}

/* Outputs a number, written exactly as on Java, and ends the line. */
void Quorum_Output_Number(double value) {
    if (value != value) {
        printf("NaN\n");
        return;
    }
    const char *sign = __builtin_signbit(value) ? "-" : "";
    double size = __builtin_fabs(value);
    if (size == __builtin_inf()) {
        printf("%sInfinity\n", sign);
        return;
    }

    Digits number = FindShortestDigits(size);
    char text[TEXT_SIZE];
    if (size == 0 || (size >= SMALLEST_PLAIN_NUMBER && size < LARGEST_PLAIN_NUMBER)) {
        *WriteDigits(text, number) = 0;
        printf("%s%s\n", sign, text);
        return;
    }
    int exponent = number.exponent;
    number.exponent = 0;
    *WriteDigits(text, number) = 0;
    printf("%s%sE%d\n", sign, text, exponent);
}
