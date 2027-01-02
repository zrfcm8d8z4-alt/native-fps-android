package ru.district.game;

/** Select the job panel only after a shift starts or while a job is active. */
final class TaxiMenuState {
    static boolean showJobMenu(boolean shift,int job,boolean driving) {
        return shift || job>=2 || (job==1 && driving);
    }
    private TaxiMenuState() {}
}
