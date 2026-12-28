# page_src.html et langues.txt -> page.html, pod/page.h et host/page.h (compressée), site/ (tableau de bord de démonstration)
import os,sys; os.chdir(os.path.dirname(os.path.abspath(__file__))); os.makedirs("site",exist_ok=True)
import base64,gzip,hashlib
from langues import Table; LANG=Table(); src=open("page_src.html").read()
def langues(h,nom):   # les trois langues : le programme, la partie fixe, les messages du maître
    o=[]; p=0; q="<script>\n{\nconst $="
    for i in (h.index(q),h.index("<script>if(!window.debout)")):
        d=i+8; f=h.index("</script>",d); o+=[h[p:d],LANG.programme(h[d:f],nom,h.count("\n",0,d)+1)]; p=f
    return ("".join(o)+h[p:]).replace("@FIXE@",LANG.fixe(h,nom)).replace("@MAITRE@",LANG.maitre(open("pod/pod.ino").read()))
def verifie():
    e=LANG.bilan()
    if e: print("\n".join(e)); print(len(e),"texte(s) à revoir dans langues.txt : la page n'est pas refaite"); sys.exit(1)
t=langues(src,"page_src.html"); demo=LANG.programme(open("demo.js").read(),"demo.js")
s=src.replace("<title>Coup d’Pod</title>","<title>Coup d’Pod, tableau de bord</title>\n<meta name=\"claude:search\" content=\"Coup d’Pod : tableau de bord d’un jeu de réflexes avec des pods lumineux, en démonstration avec 8 pods simulés, réglables jusqu’à 16. On choisit parmi 16 jeux, seul ou à deux, avec le téléphone ou juste en tapant sur les pods, on touche les pods qui s’allument, on suit la charge de chaque pod, le signal, les distances et les scores. Terrain en 3D, éclairé par les pods.\">",1)
B='''<div id="demo" style="position:relative;z-index:6;padding:8px 10px 9px;text-align:center;font-weight:600;font-size:14px;background:#10262e;color:#ecf6f8;box-shadow:0 0 0 100vmax #10262e;clip-path:inset(0 -100vmax)"><span id="d-mot">Démo : quand la partie est lancée, touche les pods.</span><div style="display:flex;gap:6px;justify-content:center;align-items:center;margin-top:6px;flex-wrap:wrap;white-space:nowrap"><button type="button" id="d-moins" aria-label="Un pod de moins" style="min-height:38px;width:40px;padding:0;background:#24434d">−</button><b id="d-nb" style="min-width:56px">8 pods</b><button type="button" id="d-plus" aria-label="Un pod de plus" style="min-height:38px;width:40px;padding:0;background:#24434d">+</button><button type="button" id="d-ch" style="min-height:38px;padding:0 11px;background:#24434d">Charger</button><button type="button" id="d-sans" style="min-height:38px;padding:0 11px;background:#24434d">Sans téléphone</button></div></div>\n'''
i=s.index('<section id="o-jouer">'); s=s[:i]+B+s[i:]; j=s.index("<script>\n{\nconst $="); s=s[:j]+'<script src="essaim.js"></script><script src="demo.js"></script>\n'+s[j:]; s=langues(s,"site")
verifie()
if os.environ.get("LANGUES_SEUL"): print(len(LANG),"traductions, rien ne manque"); sys.exit()
a=base64.b64encode(open("a.woff2","rb").read()).decode(); assert t.count("@POLICE@")==1; t=t.replace("@POLICE@",a); open("page.html","w").write(t)
z=gzip.compress(t.encode(),9,mtime=0); ident=hashlib.sha1(z+open("icone.png","rb").read()).hexdigest()[:10]
tab=lambda nom,b: f"const uint8_t {nom}[] PROGMEM = {{{','.join(map(str,b))}}};\n"
n="#pragma once\n// Le tableau de bord, une seule page sans internet, compressée (gzip). Sa source lisible est dans programme/page.html\n// PAGE_ID change avec elle : un téléphone qui a déjà cette page ne la recharge pas.\n"+f'#define PAGE_ID "{ident}"\n'+tab("PAGE",z)+tab("ICONE",open("icone.png","rb").read())
for d in ("pod/page.h","host/page.h"): open(d,"w").write(n)
print("page compressée :",len(z),"octets, icône :",os.path.getsize("icone.png"),", numéro",ident)
open("site/index.html","w").write(s.replace("@POLICE@",a)); open("site/demo.js","w").write(demo)
