// Preserve both indices on a UV seam and identify each separate texture chart.
const fs=require('fs'), dir='MergeTools/car/';
const src=fs.readFileSync(dir+'FIN_CAR.obj');
const count=2948378,uv=new Float32Array(count*2),chart=new Uint32Array(count),vertex=new Uint32Array(count);
let i=src.indexOf('\nvt ')+1,j=0;
while (src[i]===118 && src[i+1]===116){
 const stop=src.indexOf(10,i),mid=src.indexOf(32,i+3)
 uv[2*j]=Number(src.toString('ascii',i+3,mid));uv[2*j+1]=1-Number(src.toString('ascii',mid+1,src.indexOf(32,mid+1)))
 chart[j]=j;j++;i=stop+1
}
if(j!==count)throw Error('UV count '+j)
function root(a){while(chart[a]!==a){chart[a]=chart[chart[a]];a=chart[a]}return a}
function read(){
 while(i<src.length && (src[i]<48||src[i]>57))i++
 let n=0;while(src[i]>=48 && src[i]<=57)n=n*10+src[i++]-48
 return n-1
}
const corners=new Uint32Array(5672461*3);
i=src.indexOf('\nf  ')+1
for(let k=0;k<corners.length;k++){
 const a=read(),b=read();read()
 if(a<0||b<0||b>=count)throw Error('Bad corner')
 vertex[b]=a;corners[k]=b
 if(k%3)chart[root(b)]=root(corners[k-1])
}
for(let k=0;k<count;k++)chart[k]=root(k)
for(let [name,data] of Object.entries({uv,chart,vertex,corners}))
 fs.writeFileSync(dir+name+'.dat',Buffer.from(data.buffer))
console.log('texture charts',new Set(chart).size)
