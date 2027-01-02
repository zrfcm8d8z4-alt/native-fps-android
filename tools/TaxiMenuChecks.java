package ru.district.game;

public final class TaxiMenuChecks {
    public static void main(String[] args) {
        if(TaxiMenuState.showJobMenu(false,0,true))throw new AssertionError("Start shift must remain visible");
        if(!TaxiMenuState.showJobMenu(true,0,true))throw new AssertionError("Active shift");
        if(!TaxiMenuState.showJobMenu(true,1,false))throw new AssertionError("Offer outside vehicle");
        if(!TaxiMenuState.showJobMenu(false,3,false))throw new AssertionError("Finish active trip");
        if(TaxiMenuState.showJobMenu(false,0,false))throw new AssertionError("Idle");
    }
}
