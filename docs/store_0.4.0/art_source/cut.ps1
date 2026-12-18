Add-Type -AssemblyName System.Drawing
Add-Type -ReferencedAssemblies System.Drawing @'
using System;using System.Drawing;using System.Drawing.Imaging;using System.Runtime.InteropServices;
public class Cut{public static string Go(string lit,string mask,string o,int size){
 var f=PixelFormat.Format32bppArgb;Bitmap a=new Bitmap(lit),b=new Bitmap(mask);int w=a.Width,h=a.Height;var r=new Rectangle(0,0,w,h);
 var da=a.LockBits(r,ImageLockMode.ReadWrite,f);var db=b.LockBits(r,ImageLockMode.ReadOnly,f);byte[] A=new byte[w*h*4],B=new byte[w*h*4];
 Marshal.Copy(da.Scan0,A,0,A.Length);Marshal.Copy(db.Scan0,B,0,B.Length);long n=0;
 for(int i=0;i<A.Length;i+=4){byte al=(byte)(255-B[i+3]);A[i+3]=al;if(al>128)n++;}
 Marshal.Copy(A,0,da.Scan0,A.Length);a.UnlockBits(da);b.UnlockBits(db);
 Bitmap c=new Bitmap(size,size,f);using(var g=Graphics.FromImage(c)){g.InterpolationMode=System.Drawing.Drawing2D.InterpolationMode.HighQualityBicubic;g.DrawImage(a,new Rectangle(0,0,size,size));}
 c.Save(o,ImageFormat.Png);a.Dispose();b.Dispose();c.Dispose();return (n*100/(w*h))+"%";}}
'@
$K='C:\Unreal Projects\Shooter - Copy 5.7\Saved\KeyArt'; $D="$PSScriptRoot\art\cut"; New-Item -ItemType Directory -Force $D|Out-Null
Get-ChildItem $K -Filter *_lit.png | % { $n=$_.BaseName -replace '_lit$',''; "$n " + [Cut]::Go($_.FullName,"$K\${n}_mask.png","$D\$n.png",2048) }
