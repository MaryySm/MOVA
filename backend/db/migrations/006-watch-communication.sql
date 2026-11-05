-- Additive: preserve existing accounts, records, pairing and client contracts.
ALTER TABLE users ADD COLUMN guardian_relationship TEXT NOT NULL DEFAULT '';
CREATE TABLE emergency_contacts (
 profile_id UUID PRIMARY KEY REFERENCES profiles(id) ON DELETE CASCADE,
 name TEXT NOT NULL CHECK(length(trim(name)) BETWEEN 1 AND 120),
 relationship TEXT NOT NULL CHECK(length(trim(relationship)) BETWEEN 1 AND 60),
 phone TEXT NOT NULL CHECK(phone ~ '^\+[1-9][0-9]{7,14}$'),
 updated_at TIMESTAMPTZ NOT NULL DEFAULT now()
);
-- Legacy incomplete accounts remain incomplete; never invent emergency information.
CREATE PROCEDURE sp_validar_contacto(IN p_data JSONB) LANGUAGE plpgsql AS $$ BEGIN
 IF length(trim(coalesce(p_data->>'name',''))) NOT BETWEEN 1 AND 120
 OR length(trim(coalesce(p_data->>'relationship',''))) NOT BETWEEN 1 AND 60
 OR coalesce(p_data->>'phone','') !~ '^\+[1-9][0-9]{7,14}$'
 THEN CALL sp_error(400,'Nombre, relación y celular del adulto responsable son obligatorios. Usa el formato +56912345678.'); END IF;
END $$;
ALTER PROCEDURE sp_registrar_usuario(JSONB,JSONB) RENAME TO sp_registrar_usuario_base;
CREATE PROCEDURE sp_registrar_usuario(IN p_data JSONB,INOUT p_result JSONB) LANGUAGE plpgsql AS $$ BEGIN
 CALL sp_validar_contacto(p_data);
 CALL sp_registrar_usuario_base(p_data,p_result);
 UPDATE users SET guardian_relationship=trim(p_data->>'relationship') WHERE id=(p_result->'user'->>'id')::UUID;
 INSERT INTO emergency_contacts(profile_id,name,relationship,phone)
 VALUES((p_result->'profile'->>'id')::UUID,trim(p_data->>'name'),trim(p_data->>'relationship'),p_data->>'phone');
END $$;
ALTER PROCEDURE sp_insertar_perfil(UUID,JSONB,JSONB) RENAME TO sp_insertar_perfil_base;
CREATE PROCEDURE sp_insertar_perfil(IN p_user UUID,IN p_data JSONB,INOUT p_result JSONB) LANGUAGE plpgsql AS $$ BEGIN
 CALL sp_insertar_perfil_base(p_user,p_data,p_result);
 INSERT INTO emergency_contacts(profile_id,name,relationship,phone)
 SELECT (p_result->>'id')::UUID,name,guardian_relationship,phone FROM users
 WHERE id=p_user AND length(trim(guardian_relationship)) BETWEEN 1 AND 60 AND phone ~ '^\+[1-9][0-9]{7,14}$';
END $$;
CREATE PROCEDURE sp_guardar_contacto(IN p_user UUID,IN p_profile UUID,IN p_data JSONB,INOUT p_result JSONB)
LANGUAGE plpgsql AS $$ BEGIN
 CALL sp_validar_perfil(p_user,p_profile,true,true);
 CALL sp_validar_contacto(p_data);
 INSERT INTO emergency_contacts(profile_id,name,relationship,phone)
 VALUES(p_profile,trim(p_data->>'name'),trim(p_data->>'relationship'),p_data->>'phone')
 ON CONFLICT(profile_id) DO UPDATE SET name=excluded.name,relationship=excluded.relationship,phone=excluded.phone,updated_at=now()
 RETURNING to_jsonb(emergency_contacts.*) INTO p_result;
 CALL sp_registrar_historial(p_user,NULL,'contact.save',p_profile::text);
END $$;

CREATE TABLE device_queries (
 id UUID PRIMARY KEY DEFAULT gen_random_uuid(),
 device_id TEXT NOT NULL REFERENCES devices(id) ON DELETE CASCADE,
 profile_id UUID NOT NULL REFERENCES profiles(id) ON DELETE CASCADE,
 created_by UUID NOT NULL REFERENCES users(id),
 question TEXT NOT NULL CHECK(length(trim(question)) BETWEEN 1 AND 80),
 status TEXT NOT NULL DEFAULT 'pending' CHECK(status IN('pending','answered','expired')),
 created_at TIMESTAMPTZ NOT NULL DEFAULT now(),
 expires_at TIMESTAMPTZ NOT NULL DEFAULT now()+interval '15 minutes',
 delivered_at TIMESTAMPTZ, answered_at TIMESTAMPTZ, answer BOOLEAN,
 CHECK((status='answered' AND answer IS NOT NULL AND answered_at IS NOT NULL) OR
       (status<>'answered' AND answer IS NULL AND answered_at IS NULL))
);
CREATE UNIQUE INDEX device_queries_pending_idx ON device_queries(device_id) WHERE status='pending';
CREATE INDEX device_queries_history_idx ON device_queries(device_id,created_at DESC);
CREATE PROCEDURE sp_enviar_consulta(IN p_user UUID,IN p_device TEXT,IN p_question TEXT,INOUT p_result JSONB)
LANGUAGE plpgsql AS $$ DECLARE v_profile UUID; BEGIN
 CALL sp_validar_dispositivo(p_user,NULL,p_device,v_profile);
 IF length(trim(coalesce(p_question,''))) NOT BETWEEN 1 AND 80 THEN CALL sp_error(400,'La pregunta debe tener entre 1 y 80 caracteres'); END IF;
 UPDATE device_queries SET status='expired' WHERE device_id=p_device AND status='pending' AND expires_at<=now();
 IF EXISTS(SELECT 1 FROM device_queries WHERE device_id=p_device AND status='pending') THEN CALL sp_error(409,'Ya hay una consulta pendiente. Espera la respuesta o su vencimiento.'); END IF;
 INSERT INTO device_queries(device_id,profile_id,created_by,question) VALUES(p_device,v_profile,p_user,trim(p_question))
 RETURNING to_jsonb(device_queries.*) INTO p_result;
 CALL sp_registrar_historial(p_user,NULL,'query.send',p_result->>'id');
END $$;
CREATE PROCEDURE sp_procesar_respuesta(IN p_actor TEXT,IN p_device TEXT,IN p_query UUID,IN p_action TEXT,IN p_answer BOOLEAN)
LANGUAGE plpgsql AS $$ DECLARE v_profile UUID; v device_queries%ROWTYPE; BEGIN
 IF p_actor IS NULL THEN CALL sp_error(403,'Solo el reloj puede responder'); END IF;
 CALL sp_validar_dispositivo(NULL,p_actor,p_device,v_profile);
 SELECT * INTO v FROM device_queries WHERE id=p_query AND device_id=p_device FOR UPDATE;
 IF NOT FOUND THEN CALL sp_error(404,'Consulta no disponible'); END IF;
 IF v.status='answered' THEN
  IF p_action='answer' AND p_answer IS NOT NULL AND p_answer=v.answer THEN RETURN; END IF;
  IF p_action='delivered' THEN RETURN; END IF;
  CALL sp_error(409,'Esta consulta ya fue respondida');
 END IF;
 IF v.status<>'pending' OR v.expires_at<=now() THEN CALL sp_error(409,'La consulta venció'); END IF;
 IF p_action='delivered' THEN
  UPDATE device_queries SET delivered_at=coalesce(delivered_at,now()) WHERE id=p_query;
 ELSIF p_action='answer' THEN
  IF p_answer IS NULL THEN CALL sp_error(400,'La respuesta debe ser sí o no'); END IF;
  UPDATE device_queries SET delivered_at=coalesce(delivered_at,now()),answered_at=now(),answer=p_answer,status='answered' WHERE id=p_query;
  INSERT INTO notifications(id,profile_id,kind,title,body)
  VALUES(gen_random_uuid(),v_profile,'query','Respuesta del reloj',v.question||' · '||CASE WHEN p_answer THEN 'Sí 👍' ELSE 'No 👎' END);
 ELSE CALL sp_error(400,'Acción inválida'); END IF;
 CALL sp_registrar_historial(NULL,p_actor,'query.'||p_action,p_query::text);
END $$;
