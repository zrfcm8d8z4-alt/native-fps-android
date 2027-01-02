package ru.district.game;

import java.util.ArrayDeque;

/** Bounded timestamped text history. Rolling histories discard their oldest entries. */
final class DiagnosticHistory {
    private static final class Entry {
        final long time;
        final String text;
        Entry(long time,String text){this.time=time;this.text=text;}
    }
    private final ArrayDeque<Entry> entries=new ArrayDeque<>();
    private final int maxEntries,maxChars;
    private final long maxAge;
    private final boolean rolling;
    private int chars;
    DiagnosticHistory(int maxEntries,int maxChars,long maxAge,boolean rolling){
        this.maxEntries=maxEntries;this.maxChars=maxChars;this.maxAge=maxAge;this.rolling=rolling;
    }
    private void removeFirst(){chars-=entries.removeFirst().text.length()+1;}
    boolean add(long time,String text){
        if(text==null || text.length()+1>maxChars || maxEntries<=0)return false;
        int size=text.length()+1;
        if(!rolling && (entries.size()>=maxEntries || chars+size>maxChars))return false;
        while(!entries.isEmpty() && (entries.size()>=maxEntries || chars+size>maxChars ||
                maxAge>0 && time-entries.peekFirst().time>maxAge))removeFirst();
        entries.addLast(new Entry(time,text));chars+=size;return true;
    }
    void clear(){entries.clear();chars=0;}
    boolean isEmpty(){return entries.isEmpty();}
    String text(){return textSince(Long.MIN_VALUE);}
    String textSince(long since){
        StringBuilder out=new StringBuilder();
        for(Entry entry:entries)if(entry.time>=since){
            if(out.length()>0)out.append('\n');out.append(entry.text);
        }
        return out.toString();
    }
}
