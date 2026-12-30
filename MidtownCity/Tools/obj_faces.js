// Split the position and UV indices of Artec's indexed OBJ into compact arrays.
const fs=require("fs"),dir="MergeTools/car/"
const source=fs.readFileSync(dir+"FIN_CAR.obj")
const idx=new Uint32Array(3*6000000), uvs=new Uint32Array(2836035)
let pos=source.indexOf("\nf  ")+1, count=0
function read(){
    while(source[pos]<48||source[pos]>57)++pos
    let n=0
    while(source[pos]>=48&&source[pos]<=57)n=n*10+(source[pos++]-48)
    return n-1
}
while(pos<source.length-12){
    let v=read()
    uvs[v]=read()
    read()
    idx[count++]=v
}
if(count%3||count>idx.length) throw Error(count)
fs.writeFileSync(dir+"faces.bin",Buffer.from(idx.buffer,0,count*4))
fs.writeFileSync(dir+"uv.bin",Buffer.from(uvs.buffer))
console.log(count/3)
