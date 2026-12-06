int parseint(char *num_string) {
    int num = 0;
    int sign = 1;

    if (*num_string == '-') {
        sign = -1;
        num_string++;
    }

    while (*num_string >= '0' && *num_string <= '9') {
        num = num * 10 + (*num_string - '0');
        num_string++;
    }

    return num * sign;
}