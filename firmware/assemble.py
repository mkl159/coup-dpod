# page_src.html -> page.html, pod/page.h et host/page.h (compressée), site/ (tableau de bord de démonstration)
import os; os.chdir(os.path.dirname(os.path.abspath(__file__))); os.makedirs("site",exist_ok=True)
import base64,gzip,re
t=open("page_src.html").read(); a=base64.b64encode(open("a.woff2","rb").read()).decode(); assert t.count("@POLICE@")==1; t=t.replace("@POLICE@",a); open("page.html","w").write(t)
z=gzip.compress(t.encode(),9,mtime=0); old=open("pod/page.h").read(); print("ancien en-tete :",old[:200].replace("\n"," | "))
h=re.match(r"(.*?\{)",old,re.S).group(1); nom=re.search(r"(\w+)\[\]",h).group(1); queue=old[old.rindex("}"):]
corps=",".join(str(b) for b in z); n=h+corps+queue; n=re.sub(r"(\bPAGE_LEN\s*=\s*)\d+",lambda m:m.group(1)+str(len(z)),n)
for d in ("pod/page.h","host/page.h"): open(d,"w").write(n)
print(nom,"compressee",len(z),"octets ; fin :",queue[:120])
s=t.replace("<title>Coup d’Pod</title>","<title>Coup d’Pod, tableau de bord</title>\n",1)
B='''<div id="demo" style="position:relative;z-index:6;padding:8px 10px 9px;text-align:center;font-weight:600;font-size:14px;background:#10262e;color:#ecf6f8;box-shadow:0 0 0 100vmax #10262e;clip-path:inset(0 -100vmax)"><span id="d-mot">Démo : quand la partie est lancée, touche les pods.</span><div style="display:flex;gap:6px;justify-content:center;align-items:center;margin-top:6px;flex-wrap:wrap;white-space:nowrap"><button type="button" id="d-moins" aria-label="Un pod de moins" style="min-height:38px;width:40px;padding:0;background:#24434d">−</button><b id="d-nb" style="min-width:56px">8 pods</b><button type="button" id="d-plus" aria-label="Un pod de plus" style="min-height:38px;width:40px;padding:0;background:#24434d">+</button><button type="button" id="d-ch" style="min-height:38px;padding:0 11px;background:#24434d">Charger</button><button type="button" id="d-sans" style="min-height:38px;padding:0 11px;background:#24434d">Sans téléphone</button></div></div>\n'''
i=s.index('<section id="o-jouer">'); s=s[:i]+B+s[i:]; j=s.index("<script>\n{\nconst $="); s=s[:j]+'<script src="essaim.js"></script><script src="demo.js"></script>\n'+s[j:]; open("site/index.html","w").write(s)
