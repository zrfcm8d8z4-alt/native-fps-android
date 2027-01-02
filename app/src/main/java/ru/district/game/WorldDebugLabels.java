package ru.district.game;

/** Values match DebugState in world_debug.hpp. */
final class WorldDebugLabels {
    static final int UNKNOWN=0,WALK=1,WAIT=2,FALL=3,DRIVE=4,PASSENGER=5,PARKING=6,
        SHOP=7,PATROL=8,RESPOND=9,RETURN=10,CHECK=11,PICKUP=12,TAXI_WAIT=13,
        RIDE=14,DROP=15,PARKED=16,BOARD=17,GUARD=18,DRIVER=19;
    private static final String[] STATES={"НЕИЗВЕСТНО","ХОДЬБА","ОЖИДАНИЕ","ПАДЕНИЕ","ДВИЖЕНИЕ",
        "ПАССАЖИР","ПАРКОВКА","В МАГАЗИНЕ","ПАТРУЛЬ","К МЕСТУ","ВОЗВРАЩЕНИЕ","ПРОВЕРКА",
        "ПОДАЧА","ЖДЁТ ПАССАЖИРА","ПОЕЗДКА","ВЫСАДКА","ПРИПАРКОВАНО","ПОСАДКА","ПОСТ","ВОДИТЕЛЬ"};
    static String state(int state){return state>=0 && state<STATES.length?STATES[state]:STATES[0];}
    static boolean pedestrian(int type,int state){return type==0 && (state==WALK || state==WAIT || state==FALL);}
    static boolean vehicle(int type){return type==3 || type==4 || type==5;}
    static String reason(int reason){
        switch(reason){case 1:return "Ожидание";case 2:return "Препятствие";case 3:return "Падение";
            case 4:return "Игрок";case 5:return "Персонаж";case 6:return "Автомобиль";
            case 7:return "Препятствие мира";case 8:return "Светофор или перекрёсток";
            case 9:return "Знак STOP";case 10:return "Уступает дорогу";default:return "Причина неизвестна";}
    }
    private WorldDebugLabels(){}
}
