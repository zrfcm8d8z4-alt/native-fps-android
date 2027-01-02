package ru.district.game;

public final class DiagnosticHistoryChecks {
    private static void check(boolean value,String message){if(!value)throw new AssertionError(message);}
    public static void main(String[] args){
        DiagnosticHistory rolling=new DiagnosticHistory(3,9,60,true);
        check(rolling.add(0,"a") && rolling.add(30,"bb") && rolling.add(60,"c"),"add");
        check(rolling.text().equals("a\nbb\nc"),"inclusive age");
        rolling.add(61,"dd");check(rolling.text().equals("bb\nc\ndd"),"age eviction");
        rolling.add(62,"eeee");check(rolling.text().equals("dd\neeee"),"character limit");
        check(!rolling.add(63,"0123456789"),"oversize rejected");
        check(rolling.textSince(62).equals("eeee"),"time filter");
        DiagnosticHistory recording=new DiagnosticHistory(2,8,0,false);
        check(recording.add(1,"abc") && recording.add(2,"de"),"record");
        check(!recording.add(3,"f") && recording.text().equals("abc\nde"),"freeze at limit");
        recording.clear();check(recording.isEmpty() && recording.add(4,"new"),"restart");
        System.out.println("Diagnostic history checks passed");
    }
}
