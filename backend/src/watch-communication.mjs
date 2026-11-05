import { deviceAccess, profileAccess, requireUser, wrap, uuid, fail, text } from './platform.mjs';
import { procedure } from './procedures.mjs';

export async function watchCommunicationState(db, deviceId, profileId) {
 const contact=profileId?(await db.query('SELECT name,relationship,phone FROM emergency_contacts WHERE profile_id=$1',[profileId])).rows[0]:null;
 const pending=(await db.query(`SELECT id,question,created_at,expires_at,delivered_at FROM device_queries
  WHERE device_id=$1 AND status='pending' AND expires_at>now() ORDER BY created_at LIMIT 1`,[deviceId])).rows[0];
 return {emergencyContact:contact||null,pendingQuery:pending||null};
}

export function installWatchCommunication(app,pool,readState) {
 app.get('/api/profiles/:profileId/emergency-contact',wrap(async(req,res)=>{
  await profileAccess(pool,req,req.params.profileId);
  res.setHeader('Cache-Control','no-store');
  res.json((await pool.query('SELECT name,relationship,phone FROM emergency_contacts WHERE profile_id=$1',[req.params.profileId])).rows[0]||null);
 }));
 app.put('/api/profiles/:profileId/emergency-contact',wrap(async(req,res)=>{
  res.json(await procedure(pool,'sp_guardar_contacto',[requireUser(req),uuid(req.params.profileId),JSON.stringify(req.body)],true));
 }));
 app.get('/api/devices/:deviceId/queries',wrap(async(req,res)=>{
  requireUser(req);await deviceAccess(pool,req,req.params.deviceId);
  res.setHeader('Cache-Control','no-store');
  res.json((await pool.query(`SELECT id,question,created_at,expires_at,delivered_at,answered_at,answer,
   CASE WHEN status='pending' AND expires_at<=now() THEN 'expired' ELSE status END AS status
   FROM device_queries WHERE device_id=$1 ORDER BY created_at DESC LIMIT 50`,[req.params.deviceId])).rows);
 }));
 app.post('/api/devices/:deviceId/queries',wrap(async(req,res)=>{
  res.status(201).json(await procedure(pool,'sp_enviar_consulta',[requireUser(req),req.params.deviceId,text(req.body?.question,'Pregunta',80)],true));
 }));
 for(const action of ['delivered','answer']) app.post(`/api/devices/:deviceId/queries/:queryId/${action}`,wrap(async(req,res)=>{
  if(action==='answer'&&typeof req.body?.answer!=='boolean')fail(400,'La respuesta debe ser sí o no');
  await procedure(pool,'sp_procesar_respuesta',[req.principal.deviceId||null,req.params.deviceId,uuid(req.params.queryId),action,action==='answer'?req.body.answer:null]);
  res.json(await readState(pool,req.params.deviceId));
 }));
}
