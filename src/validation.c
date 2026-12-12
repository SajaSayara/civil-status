#include "validation.h"

int days_in_month(int month, int year)
{
    static const int days[] = {31,28,31,30,31,30,31,31,30,31,30,31};
    if (month < 1 || month > 12) return 0;
    if (month == 2 && year % 4 == 0 && (year % 100 != 0 || year % 400 == 0))
        return 29;
    return days[month - 1];
}

int validate_family(const Config *config, const DataSet *data,
                    const Family *f, const Baby *babies, size_t capacity)
{
    if (!config || !data || !f || !babies || f->num_babies <= 0 ||
        (size_t)f->num_babies > capacity ||
        f->father_id < 100000000U || f->father_id > 999999999U ||
        f->mother_id < 100000000U || f->mother_id > 999999999U ||
        f->father_id == f->mother_id ||
        f->last_name_index >= data->last_names.count ||
        f->hospital_index >= data->hospitals.count) return 0;
    if (config->births_mode == BIRTHS_RANGE &&
        (f->num_babies < config->min_babies || f->num_babies > config->max_babies)) return 0;
    if (config->births_mode == BIRTHS_WEIGHTED &&
        (size_t)f->num_babies > config->births_weights_count) return 0;
    for (int i = 0; i < f->num_babies; ++i) {
        const Baby *b = &babies[i];
        if (b->registration_id != 0 || b->first_name_index >= data->first_names.count ||
            (b->gender != 'M' && b->gender != 'F') ||
            (b->gender == 'M' && b->first_name_index >= data->male_count) ||
            (b->gender == 'F' && b->first_name_index < data->male_count) ||
            b->birth_date.year < config->min_birth_year ||
            b->birth_date.year > config->max_birth_year ||
            b->birth_date.day < 1 ||
            b->birth_date.day > days_in_month(b->birth_date.month, b->birth_date.year) ||
            b->birth_time.hour < 0 || b->birth_time.hour > 23 ||
            b->birth_time.minute < 0 || b->birth_time.minute > 59 ||
            b->birth_time.second < 0 || b->birth_time.second > 59) return 0;
    }
    return 1;
}
