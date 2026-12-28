# Français, anglais, espagnol : met les traductions de langues.txt dans la page, la démo et les messages du maître.
# La page source reste écrite en français. 'Démarrer' devient (LG?LG>1?'Empezar':'Start':'Démarrer'), et LG vaut 0, 1 ou 2.
# assemble.py s'en sert, et s'arrête s'il reste une phrase sans traduction, ou une traduction qui ne sert plus.
#   python3 langues.py      ce qui manque, avec la ligne
import json,os,re
from html.parser import HTMLParser
ICI=os.path.dirname(os.path.abspath(__file__)); NB='\u00a0'
MOTS={'return','typeof','case','in','of','delete','void','throw','new','else','do','instanceof','await','yield'}
def decoupe(s,i=0,gabarit=False):
    """les textes d'un programme JavaScript : (début, fin, guillemet, texte brut), sans les guillemets ; ` pour un morceau de gabarit"""
    R=[]; n=len(s); av=mot=''; prof=0
    while i<n:
        c=s[i]
        if c in ' \t\r\n': i+=1; continue
        if s.startswith('//',i): i=s.find('\n',i); i=n if i<0 else i; continue
        if s.startswith('/*',i): i=s.index('*/',i)+2; continue
        if c in '\'"':
            j=i+1
            while s[j]!=c: j+=2 if s[j]=='\\' else 1
            R.append((i+1,j,c,s[i+1:j])); i=j+1; av='x'; mot=''; continue
        if c=='`':
            j=d=i+1
            while s[j]!='`':
                if s[j]=='\\': j+=2
                elif s.startswith('${',j): R.append((d,j,'`',s[d:j])); r,j=decoupe(s,j+2,True); R+=r; j+=1; d=j
                else: j+=1
            R.append((d,j,'`',s[d:j])); i=j+1; av='x'; mot=''; continue
        if c=='/' and (av=='' or av in '(,=:[!&|?{};+-*%~^<>' or mot in MOTS):      # une expression régulière, pas une division
            j=i+1; cl=False
            while s[j]!='/' or cl:
                if s[j]=='\\': j+=1
                elif s[j]=='[': cl=True
                elif s[j]==']': cl=False
                assert s[j]!='\n',s[i-60:i+60]; j+=1
            i=j+1
            while i<n and s[i].isalpha(): i+=1
            av='x'; mot=''; continue
        if c.isalnum() or c in '_$':
            j=i
            while j<n and (s[j].isalnum() or s[j] in '_$'): j+=1
            mot=s[i:j]; av='x'; i=j; continue
        if gabarit and c=='{': prof+=1
        if gabarit and c=='}':
            if not prof: return R,i
            prof-=1
        av=c; mot=''; i+=1
    return R
def semble(x):
    """ce texte a-t-il l'air d'être écrit pour quelqu'un ?"""
    if '{' in x and ';' in x or 'precision ' in x or re.match('/[a-z]',x): return False      # un programme de la carte graphique, une adresse
    return bool(re.search("[à-öø-ÿÀ-ÖØ-ÝŒœ’«»]|[A-Za-z]{2,} [A-Za-z]|^\\W*[A-Z][a-z]{2,}|^ [a-z]{2,}|[a-z]{2,} $|[a-z]{3,} ?[.!?…]$|^ ?[,:;] ?[a-z]{2,}|^\\. [A-Za-z]",x.replace(NB,' ')))
class Table:
    def __init__(self,chemin=ICI+'/langues.txt'):
        self.T={}; self.code=[]; self.pareil=set(); self.non=set(); self.err=[]; partie=''
        for bloc in re.split(r'\n\s*\n',re.sub(r'(?m)^#.*\n?','',open(chemin).read())):
            l=[x for x in bloc.split('\n') if x.strip()]
            if not l: continue
            if l[0].startswith('== '): partie=l.pop(0)[3:]
            if partie: (self.pareil if partie.startswith('Pareil') else self.non).update(map(self.lu,l)); continue
            e={}
            for x in l:
                k,_,v=x.partition(' '); assert k in('fr','en','es','code','avant','après') and k not in e,'ligne mal écrite : '+x; e[k]=v
            assert len({'fr','code'}&set(e))==1 and 'en' in e and 'es' in e,'bloc incomplet : '+bloc
            e['sert']=0
            if 'code' in e: assert not re.match(r'[\w$]+:',e['code']),'un « code » doit être une expression : '+e['code']; self.code.append(e); continue
            for k in('fr','en','es'): e[k]=self.lu(e[k])
            for k in('avant','après'): e[k]=e[k].split(' | ') if k in e else []
            q=self.T.setdefault(e['fr'],[]); assert not any(x['avant']==e['avant'] and x['après']==e['après'] for x in q),'deux fois : '+e['fr']; q.append(e)
    @staticmethod
    def lu(x): return re.sub('^_|_$',' ',x).replace('~',NB)      # _ au bord : une espace ; ~ : une espace insécable
    @staticmethod
    def js(x): return "'"+x.replace('\\','\\\\').replace("'","\\'").replace(NB,'\\u00a0')+"'"
    def cherche(self,x,av='',ap=''):
        q=self.T.get(x.replace('\\u00a0',NB),[])
        for e in sorted(q,key=lambda e:-len(e['avant'])-len(e['après'])):
            if (not e['avant'] or av.endswith(tuple(e['avant']))) and (not e['après'] or ap.startswith(tuple(e['après']))): e['sert']+=1; return e
    @staticmethod
    def choix(fr,en,es):
        if en==es: return fr if fr==en else f'LG?{en}:{fr}'
        return f'LG>1?{es}:{fr}' if en==fr else f'LG===1?{en}:{fr}' if es==fr else f'LG?LG>1?{es}:{en}:{fr}'
    def programme(self,s,nom,ligne=1):
        P=[]
        for e in self.code:
            i=s.find(e['code'])
            while i>=0: e['sert']+=1; P.append((i,i+len(e['code']),'('+self.choix(e['code'],e['en'],e['es'])+')')); i=s.find(e['code'],i+1)
        faits=sorted(P)
        for d,f,g,x in decoupe(s):
            if any(a<=d and f<=b for a,b,_ in faits): continue
            e=self.cherche(x,s[max(0,d-90):d-(g!='`')],s[f+(g!='`'):f+90])
            if e:
                r=self.choix(g+x+g if g!='`' else self.js(e['fr']),self.js(e['en']),self.js(e['es']))
                P.append((d,f,'${'+r+'}') if g=='`' else (d-1,f+1,'('+r+')'))
            else:
                y=x.replace('\\u00a0',NB)
                if y not in self.pareil and y not in self.non and semble(x): self.err.append(f'{nom}, ligne {ligne+s.count(chr(10),0,d)} : sans traduction « {x[:110]} »   après {s[max(0,d-34):d-1]!r}')
        o=[]; p=0
        for d,f,r in sorted(P): assert d>=p,'deux traductions se chevauchent : '+s[d:f]; o+=[s[p:d],r]; p=f
        return ''.join(o)+s[p:]
    def fixe(self,html,nom):
        """les textes écrits en dur dans la page : {français:[anglais,espagnol]}, appliqué au chargement"""
        S={}; moi=self
        class H(HTMLParser):
            muet=0
            def handle_starttag(h,b,a):
                h.muet=b in('script','style')
                for k,v in a:
                    if k in('aria-label','placeholder','title','alt'): h.note(v)
            def handle_endtag(h,b): h.muet=0
            def handle_data(h,x): h.muet or h.note(x)
            def note(h,x):
                x=x.strip()
                if not re.search('[A-Za-zÀ-ÿ]{2}',x) or x in moi.pareil or x in S: return
                e=moi.cherche(x)
                if e: S[x]=[e['en'],e['es']]
                else: moi.err.append(f'{nom}, partie fixe, ligne {h.getpos()[0]} : sans traduction « {x[:110]} »')
        h=H(); h.feed(html); h.close(); return json.dumps(S,ensure_ascii=False,separators=(',',':'))
    def maitre(self,ino):
        """les refus du pod maître (réponses 4xx et 5xx de pod.ino) ; # remplace un nombre"""
        D=lambda x: re.sub(r'\d+','#',x); S={}; vus=[]
        for m in re.finditer(r'answer\(([^;]*?)\);',ino):
            if re.match(r'\s*200\b',m[1]): continue
            for x in re.findall(r'"((?:[^"\\]|\\.)*)"',m[1]):
                if x!='ok': vus.append(D(x.replace("'",'’')))
        modeles=[e for q in self.T.values() for e in q if '#' in e['fr']]
        for x in vus:
            q=[e for e in modeles if x in e['fr'] and x!=e['fr']] or [e for k,q in self.T.items() if D(k)==x for e in q[:1]]
            for e in q: e['sert']+=1; S[D(e['fr'])]=[D(e['en']),D(e['es'])]; assert len({D(e[k]).count('#') for k in('fr','en','es')})==1,'nombres : '+x
            if not q: self.err.append(f'pod.ino : message du maître sans traduction « {x} »')
        assert len(vus)>12,'messages du maître introuvables dans pod.ino'
        return json.dumps(S,ensure_ascii=False,separators=(',',':'))
    def bilan(self):
        for e in self.code: e['sert'] or self.err.append('langues.txt : ne sert plus « '+e['code'][:110]+' »')
        for q in self.T.values():
            for e in q: e['sert'] or self.err.append('langues.txt : ne sert plus « '+e['fr'][:90]+' »'+(' (avant '+' | '.join(e['avant'])+')' if e['avant'] else ''))
        return self.err
    def __len__(self): return sum(map(len,self.T.values()))+len(self.code)
if __name__=='__main__':
    os.environ['LANGUES_SEUL']='1'; exec(open(ICI+'/assemble.py').read())
