import test from 'node:test';
import assert from 'node:assert/strict';
import { randomUUID } from 'node:crypto';
import { fixture } from './fixture.mjs';

test('contacto SOS obligatorio, herencia de nuevos perfiles y permisos',async()=>{
 const f=await fixture();
 try {
  const invalid={email:`invalid-${randomUUID()}@mova.local`,name:'Tutor',profileName:'Niño',password:'MovaTest2026!'};
  for(const extra of [{},{phone:'+56912345678'},{phone:'123',relationship:'Padre'}]) {
   assert.equal((await f.request('/api/auth/register','POST',{...invalid,...extra})).status,400);
  }
  assert.equal((await f.pool.query('SELECT count(*)::int AS n FROM users WHERE email=$1',[invalid.email])).rows[0].n,0);
  const a=await f.account(),b=await f.account(),id=await f.device(a);
  const path=`/api/profiles/${a.profile.id}/emergency-contact`;
  const state=await f.request(`/api/devices/${id}/state`,'GET',undefined,a.token).then(r=>r.json());
  assert.deepEqual(state.emergencyContact,{name:'Prueba',relationship:'Tutor',phone:'+56912345678'});
  assert.equal((await f.request(path,'PUT',{name:'Erick',relationship:'Padre',phone:'+56987654321'},b.token)).status,404);
  assert.equal((await f.request(path,'PUT',{name:'Erick',relationship:'',phone:'+56987654321'},a.token)).status,400);
  assert.equal((await f.request(path,'PUT',{name:'Erick',relationship:'Padre',phone:'+56987654321'},a.token)).status,200);
  assert.equal((await f.request(`/api/devices/${id}/state`,'GET',undefined,a.token).then(r=>r.json())).emergencyContact.phone,'+56987654321');
  const profile=await f.request('/api/profiles','POST',{name:'Otro perfil'},a.token).then(r=>r.json());
  assert.equal((await f.request(`/api/profiles/${profile.id}/emergency-contact`,'GET',undefined,a.token).then(r=>r.json())).relationship,'Tutor');
 } finally {await f.cleanup();}
});

test('consultas: permisos, cola única, entrega, respuesta idempotente, concurrencia y vencimiento',async()=>{
 const f=await fixture();
 try {
  const a=await f.account(),b=await f.account(),id=await f.device(a),other=await f.device(b);
  const base=`/api/devices/${id}`;
  const pairing=await f.request(`${base}/pairing`,'POST',{},a.token).then(r=>r.json());
  const watch=await f.request('/api/pairings/redeem','POST',{code:pairing.code}).then(r=>r.json());
  const otherPair=await f.request(`/api/devices/${other}/pairing`,'POST',{},b.token).then(r=>r.json());
  const otherWatch=await f.request('/api/pairings/redeem','POST',{code:otherPair.code}).then(r=>r.json());
  const send=(token,question='¿Estás bien?')=>f.request(`${base}/queries`,'POST',{question},token);
  assert.equal((await send(b.token)).status,404);
  assert.equal((await send(watch.token)).status,403);
  assert.equal((await send(a.token,' ')).status,400);
  assert.equal((await send(a.token,'x'.repeat(81))).status,400);
  assert.equal((await send(a.token,{invalid:'question'})).status,400);
  const contenders=await Promise.all([send(a.token),send(a.token)]);
  assert.deepEqual(contenders.map(r=>r.status).sort(),[201,409]);
  const q=await contenders.find(r=>r.status===201).json();
  let state=await f.request(`${base}/state`,'GET',undefined,watch.token).then(r=>r.json());
  assert.equal(state.pendingQuery.id,q.id);
  const answer=(token,value)=>f.request(`${base}/queries/${q.id}/answer`,'POST',{answer:value},token);
  assert.equal((await answer(a.token,true)).status,403);
  assert.equal((await answer(otherWatch.token,true)).status,403);
  assert.equal((await answer(watch.token,'true')).status,400);
  assert.equal((await f.request(`${base}/queries/${q.id}/delivered`,'POST',{},watch.token)).status,200);
  const answers=await Promise.all([answer(watch.token,true),answer(watch.token,true)]);
  answers.forEach(r=>assert.equal(r.status,200));
  assert.equal((await answer(watch.token,false)).status,409);
  const notifications=await f.pool.query("SELECT count(*)::int AS n FROM notifications WHERE profile_id=$1 AND kind='query'",[a.profile.id]);
  assert.equal(notifications.rows[0].n,1);
  state=await f.request(`${base}/state`,'GET',undefined,watch.token).then(r=>r.json());assert.equal(state.pendingQuery,null);
  const expired=await send(a.token,'¿Llegaste?').then(r=>r.json());
  await f.pool.query("UPDATE device_queries SET expires_at=now()-interval '1 second' WHERE id=$1",[expired.id]);
  assert.equal((await f.request(`${base}/queries/${expired.id}/answer`,'POST',{answer:false},watch.token)).status,409);
  assert.equal((await f.request(`${base}/state`,'GET',undefined,watch.token).then(r=>r.json())).pendingQuery,null);
  assert.equal((await send(a.token)).status,201);
  const history=await f.request(`${base}/queries`,'GET',undefined,a.token).then(r=>r.json());
  assert.equal(history.find(x=>x.id===q.id).answer,true);
  assert.equal(history.find(x=>x.id===expired.id).status,'expired');
  await f.request(`/api/profiles/${a.profile.id}/members`,'POST',{email:b.user.email,role:'viewer'},a.token);
  assert.equal((await send(b.token)).status,403);
 } finally {await f.cleanup();}
});
