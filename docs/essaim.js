// leds : les 46 LED dans l'ordre d'une montre, à partir de la prise USB.
// Fait tourner plusieurs pods : chacun est une copie du vrai programme (pods.wasm), reliés par une radio simulée.
{
const dec=new TextDecoder(),enc=new TextEncoder();
class Pod{
  constructor(ess,n){this.ess=ess;this.n=n;this.prefs=new Map();this.leds=new Uint32Array(46);this.mv=4100-n%6*137;this.on=false;this.x=0;this.y=0;this.moteur=0;this.dort=false;this.sonne=0;this.derive=.96+.08*Math.random();}   // derive : l'horloge du sommeil n'est pas juste
  mA(){return this.prise!==1?0:(this.dort?this.tenu:this.x_.vite())?375:120}   // ce que ce pod prend au chargeur
  async allume(cause=0){   // cause : 0, mise en marche ; 4, la minuterie de la sieste ; 7, une tape ou le chargeur
    const P=this,E=this.ess,t0=E.t,m=()=>new Uint8Array(P.x_.memory.buffer);
    const env={now:()=>(E.t-t0)>>>0,rnd:()=>Math.random()*2**31>>>0,led:(i,c)=>{P.leds[i<28?27-i:73-i]=c>>>0},motor:v=>{P.moteur=v},power:p=>{P.puissance=p},mv:()=>P.mv,id:()=>P.n,sleep:()=>{P.dort=true;P.leds.fill(0);P.veille=P.x_.etat();P.tenu=P.x_.tenu();const n=P.x_.minuterie(),o=P.x_.rtc();P.sonne=n?E.t+Math.round(n*P.derive)+350:0;P.rtc=m().slice(o,o+P.x_.rtcn())},restart:()=>{P.aRelancer=true},
      send:(a,d,n)=>{const b=m();E.radio(P,b.slice(a,a+6),b.slice(d,d+n))},web:(c,p,n)=>{P.rep={code:c,texte:dec.decode(m().slice(p,p+n))}},
      put:(k,p,n)=>{const b=m();let e=k;while(b[e])e++;const c=dec.decode(b.slice(k,e));n<0?P.prefs.delete(c):P.prefs.set(c,b.slice(p,p+n))},
      get:(k,p,n)=>{const b=m();let e=k;while(b[e])e++;const v=P.prefs.get(dec.decode(b.slice(k,e)));if(!v)return -1;const l=Math.min(n,v.length);b.set(v.subarray(0,l),p);return l}};
    const wasi=new Proxy({},{get:()=>()=>0});
    P.leds.fill(0);P.dort=P.aRelancer=false;P.sonne=0;P.puissance=34;
    if(P.x_&&P.x_.demarrage()&&cause!==4&&cause!==7&&E.neuf)P.neuf=true;P.x_=new WebAssembly.Instance(P.neuf?E.neuf:E.module,{env,wasi_snapshot_preview1:wasi}).exports;P.x_._initialize();if(cause&&P.rtc)m().set(P.rtc,P.x_.rtc());P.x_.reveil(cause);P.x_.prise(P.prise||0);if(P.casse)P.x_.casse(P.casse);if(P.plante){P.x_.plante(P.plante);P.plante=0}P.x_.demarre();P.on=true;
  }
  recoit(mac,d,rssi){const b=new Uint8Array(this.x_.memory.buffer),o=this.x_.buf();b.set(mac,o);b.set(d,o+6);this.x_.recoit(d.length,rssi);}
  tape(){if(this.dort){if(this.veille&2){const d=this.ess.t-(this.derTape||-1e9);this.derTape=this.ess.t;if(d<80||d>400)return}this.allume(7);return}if(this.on)this.x_.tape();}
  branche(n){this.prise=n;if(this.dort){if(n===1&&this.veille&4)return this.allume(7);return}if(this.on)this.x_.prise(n);}
  web(chemin,args={}){let s=chemin+'\0';for(const k in args)s+=k+'\0'+args[k]+'\0';const d=enc.encode(s);new Uint8Array(this.x_.memory.buffer).set(d,this.x_.buf());this.rep=null;const c=this.x_.requete(d.length);return this.rep||{code:c,texte:''};}
}
class Essaim{
  constructor(module){this.module=module;this.t=1;this.pods=[];this.perte=0;this.traine=0;this.echo=0;this.vol=[];}   // perte : part des messages perdus ; traine : retard au hasard, en ms, qui peut faire croiser deux messages ; echo : part des messages reçus deux fois
  async ajoute(maitre,x,y,garnit,neuf){const p=new Pod(this,this.pods.length);p.x=x;p.y=y;p.neuf=!!neuf;if(maitre)p.prefs.set('master',new Uint8Array([1]));if(garnit)garnit(p.prefs);this.pods.push(p);await p.allume();return p;}
  radio(de,mac,d){if(this.t<(de.muet||0))return;if(this.compte)this.compte(de,mac,d);const tous=mac[0]===255;for(const p of this.pods){if(p===de||!p.on||p.dort)continue;if(!tous&&mac[5]!==p.n)continue;if(this.perte&&Math.random()<this.perte)continue;
    const dist=Math.max(.3,Math.hypot(p.x-de.x,p.y-de.y)),rssi=Math.max(-95,Math.round(-48+(de.puissance-34)/4-24*Math.log10(dist)+(Math.random()-.5)*4));const mac2=[2,0,0,0,0,de.n];if(!this.traine&&!this.echo){p.recoit(mac2,d,rssi);continue}for(let k=0;k<(Math.random()<this.echo?2:1);k++)this.vol.push([this.t+k*Math.ceil(Math.random()*40)+Math.floor(Math.random()*(this.traine+1)),p,mac2,d,rssi])}}
  pas(){this.t++;if(this.vol.length){const v=this.vol;this.vol=[];for(const m of v)if(m[0]>this.t)this.vol.push(m);else if(m[1].on&&!m[1].dort)m[1].recoit(m[2],m[3],m[4])}for(const p of this.pods)if(p.dort){if(p.on&&p.sonne&&this.t>=p.sonne)p.allume(4)}else if(p.on){p.x_.boucle();if(p.aRelancer){p.on=false;this.attente=p.allume().then(()=>{this.attente=null})}}}
}
globalThis.Essaim=Essaim;
}
