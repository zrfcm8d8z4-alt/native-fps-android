package ru.district.game;
final class WorldLayout {
 static final int[][] TILES={{0,0},{-1,0},{-2,0},{-2,-1},{-2,-2},{-1,-2},{0,-2},{0,-3},{-1,-1},{0,-1}};
 static int tile(float x,float z){
  for(int i=0;i<TILES.length;i++){float a=TILES[i][0]*140,b=TILES[i][1]*140;
   if(x>=a-70&&x<a+70&&z>=b-70&&z<b+70)return i;}
  return -1;
 }
 static float distance(int i,float x,float z){
  if(i==0)return 0;
  float dx=Math.max(0,Math.abs(x-TILES[i][0]*140)-70);
  float dz=Math.max(0,Math.abs(z-TILES[i][1]*140)-70);
  return (float)Math.hypot(dx,dz);
 }
 private WorldLayout(){}
}
