#include "settings.h"
#include "summary.h"

int showSettings(Config *config)
{
    return config ? 1 : -1;
}

int captureFinalSummary(
    FinalSummary *summary,
    const SharedState *shared,
    int success)
{
    (void)summary;
    (void)shared;
    (void)success;

    return -1;
}

int showFinalSummary(
    const FinalSummary *summary)
{
    (void)summary;

    return 0;
}

void freeFinalSummary(
    FinalSummary *summary)
{
    (void)summary;
}