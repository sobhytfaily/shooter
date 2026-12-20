import sys,re
def load(p): return [float(x) for x in re.findall(r'YAVG=([\d.]+)',open(p).read())]
for n in sys.argv[1:]:
    a=load(f'lum_{n}.txt'); b=load(f'all_{n}.txt')
    g=[i for i in range(1,len(a)) if a[i]-a[i-1]>5]; w=[i for i in range(1,len(b)) if b[i]-b[i-1]>9]
    print(n,len(a),'gun',g,'| all',w)
