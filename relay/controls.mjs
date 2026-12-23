// A gesture belongs to a short-lived support session and one board view.
// A later local touch invalidates the view even if the bitmap looks identical.
const headers={'Cache-Control':'private, no-store'};
const empty=status=>new Response(null,{status,headers});
const commandKey='support/gesture';
export async function gesture(request,bucket,readBody) {
  const m=(await bucket.head('support/current'))?.customMetadata;
  if(!m?.id || m.id!==request.headers.get('X-Share') || Number(m.until)<=Date.now() ||
     !m.view || Date.now()-Number(m.time)>12000) return empty(409);
  const bytes=await readBody(request,256);
  let input;
  try {input=JSON.parse(new TextDecoder().decode(bytes))}catch{return empty(400)}
  if(input?.view!==m.view) return empty(409);
  const coords=[input.x,input.y,input.toX,input.toY];
  if(!coords.every((v,i)=>Number.isInteger(v) && v>=0 && v<(i%2?240:320)))return empty(400);
  const old=await bucket.head(commandKey);
  const last=old?.customMetadata;
  if(last?.session===m.id && last.id!==m.ack && +last.until>Date.now())return empty(409);
  const id=crypto.randomUUID().slice(0,8);
  const meta={session:m.id,view:m.view,id,until:String(Date.now()+15000),coords:coords.join(',')};
  const saved=await bucket.put(commandKey,id,{customMetadata:meta,
    onlyIf:old?{etagMatches:old.etag}:{etagDoesNotMatch:'*'}});
  return saved?Response.json({id},{status:202,headers}):empty(409);
}
export async function pendingGesture(bucket,m){
  if(!m.view)return {};
  const cmd=(await bucket.head(commandKey))?.customMetadata;
  if(!cmd || cmd.session!==m.id || cmd.view!==m.view || +cmd.until<=Date.now() ||
     cmd.id===m.ack || +m.until<=Date.now()) return {};
  return {'X-Gesture':cmd.id+','+cmd.coords};
}
