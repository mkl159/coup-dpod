// Démonstration : des pods simulés (8 au départ, 16 au plus) qui font tourner le vrai programme (pods.wasm). Le tableau de bord parle au pod maître comme en vrai.
{
let essaim,dernier=0;
// Historique inventé, au format du pod maître (pod.ino, Run et Totals), pour que la page Progrès ait quelque chose à montrer.
window.exemple=(LG?LG>1?'Ejemplo: estas partidas son inventadas, para enseñarte la página.':'Example: these games are made up, to show you the page.':'Exemple : ces parties sont inventées, pour te montrer la page.');
const invente=pf=>{
  let g=7;const al=()=>(g=(g*16807)%2147483647)/2147483647,H=864e5,auj=new Date();auj.setHours(18,20,0,0);
  const NOMS=[['Léa',0],['Tom',1],['Zoé',4]],PLUS=[[-45,2,0],[0,3,-.6],[35,-2,1.6]],CJ=Array(15).fill(0),L=[],JEUX=[0,3,1,4,0,3,2,6,0,1,4,3,12,5,0,8,3,4,1,14,0,3,7,9,15,0,15];let k=0;
  for(let j=69;j>=0;j--){if(j>3&&al()<.5)continue;const f=1-j/69,n=1+(al()*3.4|0);for(let i=0;i<n;i++){const m=JEUX[k++%JEUX.length],b=al()-.5,qui=[0,0,1,2,0,1,2][al()*7|0],P=PLUS[qui],r={j:[qui+1,m===2||m===12||m===14?(qui+1)%3+1:0],q:Math.floor((+auj-j*H+i*24e4-(j?0:72e5))/1000),m,x:al()*3|0,e:0,d:m===3||m===4||m===8||m>11&&m<15?0:30,t:30,a:Math.round(610-215*f**.7+b*90+P[0])};
    if(m===3)r.v=Math.max(2,Math.round(3+4.600*f+b*2.4+P[2])),r.a=0,r.h=r.v*(r.v+1)/2,r.t=r.h*2;else if(m===4)r.v=Math.round(13+22*f+b*8),r.t=Math.round(r.v*1.1);else if(m===8)r.v=Math.round(12+9*f+b*6),r.t=45;else if(m===6||m===7)r.v=Math.round(8+7*f+b*3);else if(m===14)r.v=Math.round(14+15*f+b*6);else if(m===2){const u=14+(al()*9|0),w=14+(al()*9|0);r.v=u<<8|w;r.h=u+w}else if(m===12){const w=al()*5|0;r.v=al()<.5?5<<8|w:w<<8|5;r.h=26+w*4;r.t=50}else r.v=Math.round(24+13*f+b*6+P[1]);
    if(m===1||m===9)r.e=Math.round(6*(1-f)+al()*1.6);if(!r.h)r.h=m===6?r.v*5:m===7?r.v*2:r.v;L.push(r)}}
  const tot=new DataView(new ArrayBuffer(108)),J=new Uint8Array(320*15),v=new DataView(J.buffer);let hits=0,s=0;const G=Array(16).fill(0),PD=[0,0,0,0,0];
  L.forEach((r,i)=>{const o=i*20;v.setUint32(o,r.q,true);[r.m,5|1<<5,r.x,r.e].forEach((x,k)=>v.setUint8(o+4+k,x));[r.v,r.a,Math.round(r.a*.64),r.h,r.d|r.j[0]<<12,r.t|r.j[1]<<12].forEach((x,k)=>v.setUint16(o+8+2*k,x,true));hits+=r.h;s+=r.t;if(r.j[1]){const u=r.m===2?r.v>>8:r.h>>1;CJ[r.j[0]-1]+=u;CJ[r.j[1]-1]+=r.h-u}else CJ[r.j[0]-1]+=r.h;G[r.m]++;for(let h=0;h<r.h;h++)PD[[0,1,2,3,4,1,3,0,1][al()*9|0]]++});
  [L.length,hits,s].forEach((x,i)=>tot.setUint32(4*i,x,true));G.forEach((x,i)=>tot.setUint16(12+2*i,x,true));PD.forEach((x,i)=>tot.setUint32(44+4*i,x,true));
  const JB=new Uint8Array(390),CB=new DataView(new ArrayBuffer(60));NOMS.forEach(([n,c],i)=>{JB.set(new TextEncoder().encode(n),i*26);JB[i*26+25]=c});CJ.forEach((x,i)=>CB.setUint32(4*i,x,true));pf.set('joueurs',JB);pf.set('coups',new Uint8Array(CB.buffer));
  pf.set('tot',new Uint8Array(tot.buffer));for(let b=0;b<15;b++)pf.set('j'+b,J.slice(b*320,b*320+320));
};
const PLACES=[[0,0],[1.6,1.1],[3.2,.2],[2.6,-1.9],[.6,-2.2],[-1.4,-1.2],[-1.7,.9],[1.5,-.5],[3.9,-1.2],[2.9,1.7],[.1,1.9],[-2.6,-.3],[-.6,-3.1],[1.8,-3.3],[4.4,1.1],[-1.9,2.3]],PILES=[4060,3890,3700,4120,3380,3780,3930,3640],ch=[],$=i=>document.getElementById(i);
const OCV=[[0,3000],[5,3200],[12,3350],[20,3450],[30,3550],[45,3650],[58,3750],[70,3850],[80,3950],[91,4050],[100,4150]],mvDe=s=>{let i=1;while(i<10&&s>OCV[i][0])i++;const[a,b]=OCV[i-1],[c,d]=OCV[i];return b+(d-b)*(s-a)/(c-a)},socDe=v=>{let i=1;while(i<10&&v>OCV[i][1])i++;const[a,b]=OCV[i-1],[c,d]=OCV[i];return a+(c-a)*(v-b)/(d-b)};
const plus=async e=>{const i=e.pods.length,p=await e.ajoute(i===0,...PLACES[i],i?null:invente);p.mv=PILES[i%8]-(i>7?60:0);if(ch.length)enCharge(p);return p};
const enCharge=p=>{p.soc=socDe(p.mv);p.branche(1)};
// la charge en accéléré : une seconde ici vaut dix minutes
const charge=()=>{for(const p of essaim.pods)if(p.prise===1&&p.on){const i=p.mA();p.soc=Math.min(100,(p.soc??socDe(p.mv))+i*600/3600/33.5);p.mv=Math.round(mvDe(p.soc)+i*.2);if(p.soc>=100){p.mv=4180;p.branche(2)}}};
const banniere=()=>{$('d-sans').textContent=window.brut?(LG?LG>1?'Con teléfono':'With phone':'Avec téléphone'):(LG?LG>1?'Sin teléfono':'No phone':'Sans téléphone');$('d-mot').textContent=window.brut?(LG?LG>1?'Da 3 toques rápidos a un pod y luego uno por juego. No toques más: ¡ya empieza!':'Tap a pod 3 times quickly, then once per game. Hands off: here we go.':'Tape 3 fois vite sur un pod, puis une fois par jeu. Ne touche plus : c’est parti.'):(LG?LG>1?'Demo: cuando empiece la partida, toca los pods.':'Demo: once the game has started, tap the pods.':'Démo : quand la partie est lancée, touche les pods.');$('d-nb').textContent=essaim.pods.length+' pods';$('d-moins').disabled=essaim.pods.length<3;$('d-plus').disabled=essaim.pods.length>15;$('d-ch').textContent=ch.length?(LG?LG>1?'Desenchufar':'Unplug':'Débrancher'):(LG?LG>1?'Cargar':'Charge':'Charger')};
const passe=n=>{for(let i=0;i<n;i++)essaim.pas()};
window.couper=i=>essaim.pods[i].allume();   // son courant coupe un instant : il repart de zéro
window.taper=i=>{const p=essaim&&essaim.pods[i];if(p)p.tape()};
window.choquer=(i,mg)=>essaim.pods[i].x_.choc(mg);
// Une vraie table transmet les coups : un coup dessus secoue tous les pods (i vide), une tape sur un pod secoue un peu les autres
window.cogner=i=>{const al=(a,b)=>Math.round(a+Math.random()*(b-a));essaim.pods.forEach((p,j)=>{if(p.on&&!p.dort)p.x_.choc(i==null?al(1600,2700):j===i?al(6000,9500):al(1200,2300))})};
window.abimer=(i,b)=>{const p=essaim.pods[i];p.casse=b;p.x_.casse(b)};   // panne : 1 vibreur, 2 LED, 4 capteur (pour les essais)
window.pret=(async()=>{
  const m=await WebAssembly.compile(await(await fetch('pods.wasm')).arrayBuffer());
  const e=new Essaim(m);
  for(let i=0;i<8;i++){const p=await plus(e);if(i===3)enCharge(p)}
  for(let i=0;i<6000;i++)e.pas();
  essaim=e;banniere();setInterval(charge,1000);
  $('d-plus').onclick=async()=>{await plus(e);passe(2500);banniere()};
  $('d-moins').onclick=()=>{const p=e.pods.pop();p.on=false;passe(4500);e.pods[0].web('/forget');banniere()};
  $('d-ch').onclick=()=>{if(ch.length){ch.length=0;e.pods.forEach(p=>p.branche(0))}else{ch.push(1);e.pods.forEach(enCharge);const b=document.querySelectorAll('nav button')[1];if(b)b.click()}passe(1100);banniere()};
  $('d-sans').onclick=()=>{window.brut=!window.brut;const b=document.querySelector('nav button');if(b)b.click();window.feuille(window.brut?'sans':'');e.pods[0].web('/stop');e.pods[0].web('/controle',{fin:1});banniere()};
  const tic=t=>{const n=Math.min(100,Math.round(t-dernier));dernier+=n;if(t-dernier>200)dernier=t;for(let i=0;i<n;i++)e.pas();requestAnimationFrame(tic)};
  requestAnimationFrame(t=>{dernier=t;tic(t)});
})();
window.pret.catch(()=>{$('demo').textContent=(LG?LG>1?'La demo no arranca en este navegador. Prueba con Chrome o Safari actualizados.':'The demo won’t start in this browser. Try an up-to-date Chrome or Safari.':'La démo ne démarre pas dans ce navigateur. Essaie avec Chrome ou Safari à jour.')});
window.api=async(chemin,o)=>{
  const [p,q]=chemin.split('?'),args=Object.fromEntries(new URLSearchParams(o&&o.body||q||''));
  const m=essaim.pods[0];if(!m.on)throw new Error('redémarrage');
  if(m.dort){if(m.veille&2)throw new Error((LG?LG>1?'apagado':'off':'éteint'));await m.allume()}
  if(p==='/raz')window.exemple='';
  const r=m.web(p,args);
  return{ok:r.code<400,text:async()=>r.texte,json:async()=>JSON.parse(r.texte)};
};
}
