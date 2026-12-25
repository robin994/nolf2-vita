// ------------------------------------------------------------------------- //
//
// Vita: the part of a test's script (vita_padscript.h) that knows the game:
// where the player is, what to aim at, which level is being played. It only
// moves the sticks; the rest is the game's own. Positions are the level file's
// (tools/world_objects.py); SetPos and GetPos agree after ApplyWorldOffset 0.
// Included by the client shell's reader, inside its anonymous namespace.
//
// ------------------------------------------------------------------------- //

	bool PadBot_Pos(LTVector* pPos)
	{
		HLOCALOBJ h = g_pLTClient->GetClientObject();
		if (!h || !g_pPlayerMgr)
			return false;
		g_pLTClient->GetObjectPos(h, pPos);
		return true;
	}

	bool PadBot_Playing()
	{
		return g_pInterfaceMgr && g_pInterfaceMgr->GetGameState() == GS_PLAYING && g_pGameClientShell
			&& g_pGameClientShell->IsWorldLoaded() && g_pPlayerMgr;
	}

	// Whether the world is not between the eye and a character's chest
	bool PadBot_Sees(LTVector v)
	{
		IntersectQuery q;
		IntersectInfo i;
		g_pLTClient->GetObjectPos(g_pPlayerMgr->GetCamera(), &q.m_From);
		v.y += 20.0f;
		q.m_To = v;
		HOBJECT aMine[] = { g_pLTClient->GetClientObject(), g_pPlayerMgr->GetMoveMgr()->GetObject(), NULL };
		q.m_Flags = INTERSECT_OBJECTS | IGNORE_NONSOLID;
		q.m_FilterFn = ObjListFilterFn;
		q.m_pUserData = aMine;
		uint32 nType = OT_NORMAL;
		if (g_pLTClient->IntersectSegment(&q, &i))
			g_pCommonLT->GetObjectType(i.m_hObject, &nType);
		return nType != OT_WORLDMODEL;		// the world, doors and glass
	}

	// Whether one can stand there: open towards vTo, and a floor below
	bool PadBot_Room(const LTVector& vTo, const LTVector& v)
	{
		IntersectQuery q;
		IntersectInfo i;
		q.m_Flags = IGNORE_NONSOLID;
		q.m_From = vTo;
		q.m_To = v;
		if (g_pLTClient->IntersectSegment(&q, &i))
			return false;
		q.m_From = v;
		q.m_To = v;
		q.m_To.y -= 90.0f;
		return g_pLTClient->IntersectSegment(&q, &i);
	}

	// Whether somebody of another model than pWho's is on the line of fire
	bool PadBot_Between(const LTVector& v, const LTVector& vTo, const char* pWho)
	{
		CSpecialFXList* pList = g_pGameClientShell->GetSFXMgr()->GetFXList(SFX_CHARACTER_ID);
		const LTVector vLine = vTo - v;
		for (int i = 0; pList && i < pList->GetSize(); i++)
		{
			CCharacterFX* p = (CCharacterFX*)(*pList)[i];
			if (!p || !p->GetServerObj() || p->GetServerObj() == g_pLTClient->GetClientObject() || p->m_cs.bIsPlayer)
				continue;
			const char* pName = g_pModelButeMgr->GetModelName(p->m_cs.eModelId);
			if (!pName || !stricmp(pName, pWho))		// none: it has only just appeared
				continue;
			LTVector vHim;
			g_pLTClient->GetObjectPos(p->GetServerObj(), &vHim);
			const LTVector vOff = vHim - v;
			// Up to well past the target: the bullets go on
			float t = vOff.Dot(vLine) / vLine.Dot(vLine);
			if (t > 0.0f && t < 3.0f && (vOff - vLine * t).Mag() < 60.0f)
				return true;
		}
		return false;
	}

	// The nearest living character but the player, within fMax
	CCharacterFX* PadBot_Enemy(const LTVector& vMe, float fMax, LTVector* pPos, float* pDist, const char* pWho = "", bool bNot = false)
	{
		CSpecialFXList* pList = g_pGameClientShell->GetSFXMgr()->GetFXList(SFX_CHARACTER_ID);
		CCharacterFX* pBest = NULL;
		*pDist = fMax;
		for (int i = 0; pList && i < pList->GetSize(); i++)
		{
			CCharacterFX* p = (CCharacterFX*)(*pList)[i];
			if (!p || !p->GetServerObj() || p->GetServerObj() == g_pLTClient->GetClientObject() || p->m_cs.bIsPlayer)
				continue;
			const char* pName = g_pModelButeMgr->GetModelName(p->m_cs.eModelId);
			if (*pWho && (pName && !stricmp(pName, pWho)) == bNot)
				continue;
			LTVector v;
			g_pLTClient->GetObjectPos(p->GetServerObj(), &v);
			if (bNot && (p->IsUnconscious() || !PadBot_Sees(v)))
				continue;
			const float f = (v - vMe).Mag();
			if (f < *pDist)
			{
				*pDist = f;
				*pPos = v;
				pBest = p;
			}
		}
		return pBest;
	}

	// Begins the next section when its condition holds
	void PadBot_Sections(float fTotal)
	{
		const int n = g_nNolf2Section + 1;
		if (n >= g_nPadSections)
			return;
		const char* p = g_aPadSection[n];
		char aName[64];
		float x, z, r;
		bool bGo = false;
		LTVector v, vEnemy;
		if (sscanf(p, "@after %f", &r) == 1)
			bGo = fTotal - g_aNolf2Section[n - 1] >= r;
		else if (!PadBot_Playing() || !PadBot_Pos(&v))
			return;
		else if (sscanf(p, "@level %63s", aName) == 1)
		{
			const char* pWorld = g_pMissionMgr ? g_pMissionMgr->GetCurrentWorldName() : "";
			const char* pBase = pWorld;
			for (const char* q = pWorld; *q; q++)
				if (*q == '\\' || *q == '/')
					pBase = q + 1;
			bGo = !stricmp(pBase, aName);
		}
		else if (sscanf(p, "@near %f %f %f", &x, &z, &r) == 3)
			bGo = (v.x - x) * (v.x - x) + (v.z - z) * (v.z - z) <= r * r;
		else if (sscanf(p, "@clear %f", &r) == 1)
			bGo = !PadBot_Enemy(v, r, &vEnemy, &x);
		else if (sscanf(p, "@who %63s %f %f %f", aName, &x, &z, &r) == 4)
		{
			float f;
			bGo = PadBot_Enemy(LTVector(x, v.y, z), r + 200.0f, &vEnemy, &f, aName)
				&& (vEnemy.x - x) * (vEnemy.x - x) + (vEnemy.z - z) * (vEnemy.z - z) <= r * r;
		}
		else if (sscanf(p, "@gone %63s", aName) == 1)
			bGo = !PadBot_Enemy(v, 1e9f, &vEnemy, &x, aName);
		if (!bGo)
			return;
		g_aNolf2Section[n] = fTotal;
		g_nNolf2Section = n;
		nolf2_log("script: %.1f s, section %d: %s", fTotal, n, p);
	}

	unsigned char PadBot_Axis(float f)
	{
		return (unsigned char)(128 + 127 * (f > 1.0f ? 1.0f : f < -1.0f ? -1.0f : f));
	}

	// The gadget targets near the player, and what the eye's ray meets first
	void PadBot_Gadgets(const LTVector& vMe)
	{
		CSpecialFXList* pList = g_pGameClientShell->GetSFXMgr()->GetFXList(SFX_GADGETTARGET_ID);
		bool bAny = false;
		for (int i = 0; pList && i < pList->GetSize(); i++)
		{
			CGadgetTargetFX* p = (CGadgetTargetFX*)(*pList)[i];
			if (!p || !p->GetServerObj())
				continue;
			LTVector v, vDims;
			g_pLTClient->GetObjectPos(p->GetServerObj(), &v);
			if ((v - vMe).Mag() > 300.0f)
				continue;
			uint32 nFlags = 0, nUser = 0;
			g_pPhysicsLT->GetObjectDims(p->GetServerObj(), &vDims);
			g_pCommonLT->GetObjectFlags(p->GetServerObj(), OFT_Flags, nFlags);
			g_pCommonLT->GetObjectFlags(p->GetServerObj(), OFT_User, nUser);
			nolf2_log("gadget: type %d at %.0f %.0f %.0f dims %.0f %.0f %.0f, on %d, flags %x user %x", (int)p->GetType(),
				v.x, v.y, v.z, vDims.x, vDims.y, vDims.z, p->IsPowerOn() ? 1 : 0, (unsigned)nFlags, (unsigned)nUser);
			bAny = true;
		}
		// The things to pick up near, seen or not
		pList = g_pGameClientShell->GetSFXMgr()->GetFXList(SFX_PICKUPITEM_ID);
		for (int i = 0; pList && i < pList->GetSize(); i++)
		{
			CSpecialFX* p = (*pList)[i];
			LTVector v;
			if (!p || !p->GetServerObj())
				continue;
			g_pLTClient->GetObjectPos(p->GetServerObj(), &v);
			if ((v - vMe).Mag() > 200.0f)
				continue;
			uint32 nFlags = 0, nUser = 0;
			g_pCommonLT->GetObjectFlags(p->GetServerObj(), OFT_Flags, nFlags);
			g_pCommonLT->GetObjectFlags(p->GetServerObj(), OFT_User, nUser);
			nolf2_log("pickup: at %.0f %.0f %.0f, flags %x user %x", v.x, v.y, v.z, (unsigned)nFlags, (unsigned)nUser);
			bAny = true;
		}
		pList = g_pGameClientShell->GetSFXMgr()->GetFXList(SFX_PLAYERVEHICLE_ID);
		for (int i = 0; pList && i < pList->GetSize(); i++)
		{
			CSpecialFX* p = (*pList)[i];
			if (!p || !p->GetServerObj())
				continue;
			LTVector v, vVel;
			uint32 nFlags = 0;
			g_pLTClient->GetObjectPos(p->GetServerObj(), &v);
			g_pCommonLT->GetObjectFlags(p->GetServerObj(), OFT_Flags, nFlags);
			g_pPhysicsLT->GetVelocity(g_pPlayerMgr->GetMoveMgr()->GetObject(), &vVel);
			nolf2_log("vehicle: at %.0f %.0f %.0f, flags %x; the player's physics %d, speed %.0f", v.x, v.y, v.z, (unsigned)nFlags,
				(int)g_pPlayerMgr->GetMoveMgr()->GetVehicleMgr()->GetPhysicsModel(), vVel.Mag());
			bAny = true;
		}
		if (!bAny)
			return;
		LTRotation r;
		IntersectQuery q;
		IntersectInfo i;
		g_pLTClient->GetObjectPos(g_pPlayerMgr->GetCamera(), &q.m_From);
		g_pLTClient->GetObjectRotation(g_pPlayerMgr->GetCamera(), &r);
		q.m_To = q.m_From + r.Forward() * 1000.0f;
		q.m_Flags = INTERSECT_OBJECTS | INTERSECT_HPOLY | IGNORE_NONSOLID;
		// Not the player's own body
		CCharacterFX* pMe = g_pGameClientShell->GetSFXMgr()->GetCharacterFX(g_pLTClient->GetClientObject());
		HOBJECT aMine[] = { g_pLTClient->GetClientObject(), g_pPlayerMgr->GetMoveMgr()->GetObject(), pMe ? pMe->GetHitBox() : NULL, NULL };
		q.m_FilterFn = ObjListFilterFn;
		q.m_pUserData = aMine;
		if (g_pLTClient->IntersectSegment(&q, &i))
		{
			LTVector v(0.0f, 0.0f, 0.0f), vDims(0.0f, 0.0f, 0.0f);
			uint32 nType = 0, nUser = 0;
			g_pLTClient->GetObjectPos(i.m_hObject, &v);
			g_pPhysicsLT->GetObjectDims(i.m_hObject, &vDims);
			g_pCommonLT->GetObjectType(i.m_hObject, &nType);
			g_pCommonLT->GetObjectFlags(i.m_hObject, OFT_User, nUser);
			nolf2_log("eye: %.0f %.0f %.0f meets %.0f %.0f %.0f: object type %u at %.0f %.0f %.0f dims %.0f %.0f %.0f user %x surface %d",
				q.m_From.x, q.m_From.y, q.m_From.z, i.m_Point.x, i.m_Point.y, i.m_Point.z, (unsigned)nType,
				v.x, v.y, v.z, vDims.x, vDims.y, vDims.z, (unsigned)nUser,
				i.m_hPoly != INVALID_HPOLY ? (int)GetSurfaceType(i.m_hPoly) : -1);
		}
	}

	// Escorting, nobody to shoot: whether to press the action button now. Stood
	// still for fWait s, away from the one escorted or with it in the way of a
	// shot: put beside it, a side a time
	bool PadBot_Beside(const LTVector& vMe, const LTVector& vHim, float fDist, float fTotal, float fWait)
	{
		static LTVector s_vLast(0.0f, 0.0f, 0.0f);
		static float s_fMoved, s_fPress;
		static int s_nSide;
		CTargetMgr* pTarget = g_pPlayerMgr->GetTargetMgr();
		const bool bCan = pTarget && !stricmp(pTarget->GetTargetString(), "talk");
		if (bCan || (vMe - s_vLast).Mag() > 25.0f)
		{
			s_vLast = vMe;
			s_fMoved = fTotal;
		}
		if (fTotal - s_fMoved > fWait)
		{
			char a[80];
			const float t = 0.785398f * (float)(s_nSide++ * 3);
			snprintf(a, sizeof(a), "SetPos %.0f %.0f %.0f", vHim.x + 55.0f * sinf(t), vHim.y + 8.0f, vHim.z + 55.0f * cosf(t));
			nolf2_log("script: %.1f s, beside, from %.0f away: %s", fTotal, fDist, a);
			g_pLTClient->RunConsoleString(a);
			s_fMoved = fTotal;
		}
		if (bCan && fTotal - s_fPress > 2.0f)
			s_fPress = fTotal;
		return bCan && fTotal - s_fPress < 0.3f;
	}

	int PadBot_Count(IDList* p) { return p ? (int)p->m_IDArray.size() : -1; }

	void PadBot_Line(const PadScriptLine& l, SceCtrlData* pCtrl, float fTotal)
	{
		if (l.nWeapon)
		{
			CPlayerStats* p = g_pPlayerStats;
			static float s_fAsked;
			if (PadBot_Playing() && (p->GetCurrentWeapon() != l.nWeapon || p->GetCurrentAmmo() != l.nAmmo) && fTotal - s_fAsked > 1.0f)
			{
				g_pPlayerMgr->ChangeWeapon((uint8)l.nWeapon, (uint8)l.nAmmo);
				s_fAsked = fTotal;
			}
			return;
		}
		if (!l.bGo && !l.nLook && !l.bState)
			return;
		if (l.bState)
		{
			static float s_fNext;
			if (fTotal < s_fNext)
				return;
			s_fNext = fTotal + 1.0f;
			LTVector v(0.0f, 0.0f, 0.0f), vEnemy(0.0f, 0.0f, 0.0f);
			float fEnemy = 0.0f;
			if (!PadBot_Pos(&v))
			{
				nolf2_log("state: %.0f s, game state %d, no player", fTotal, g_pInterfaceMgr ? (int)g_pInterfaceMgr->GetGameState() : -1);
				return;
			}
			CPlayerStats* s = g_pPlayerStats;
			CCharacterFX* pEnemy = PadBot_Enemy(v, 1e9f, &vEnemy, &fEnemy);
			CTargetMgr* pTarget = g_pPlayerMgr->GetTargetMgr();
			nolf2_log("state: %.0f s, game %d, at %.0f %.0f %.0f view %.2f %.2f, health %u armor %u, weapon %d ammo %d x %u, "
				"objectives %d done %d optional %d intel %d, target \"%s\", nearest %.0f at %.0f %.0f %.0f%s %s, aim %.2f zoom %d duck %d",
				fTotal, (int)g_pInterfaceMgr->GetGameState(), v.x, v.y, v.z, g_pPlayerMgr->GetYaw(), g_pPlayerMgr->GetPitch(),
				(unsigned)s->GetHealth(), (unsigned)s->GetArmor(), s->GetCurrentWeapon(), s->GetCurrentAmmo(), (unsigned)s->GetCurrentAmmoCount(),
				PadBot_Count(s->GetObjectives()), PadBot_Count(s->GetCompletedObjectives()), PadBot_Count(s->GetOptionalObjectives()),
				s->GetIntelList() ? (int)s->GetIntelList()->GetCount() : -1, pTarget ? pTarget->GetTargetString() : "",
				pEnemy ? fEnemy : -1.0f, vEnemy.x, vEnemy.y, vEnemy.z, pEnemy && pEnemy->IsUnconscious() ? " asleep" : "",
				pEnemy ? g_pModelButeMgr->GetModelName(pEnemy->m_cs.eModelId) : "",
				g_fVitaAim, (int)g_pPlayerMgr->IsZoomed(), (int)g_pPlayerMgr->GetMoveMgr()->IsDucking());
			PadBot_Gadgets(v);
			return;
		}
		LTVector v;
		if (!PadBot_Playing() || !PadBot_Pos(&v))
			return;
		const float fYaw = g_pPlayerMgr->GetYaw();
		if (l.bGo)
		{
			const float dx = l.aGo[0] - v.x, dz = l.aGo[1] - v.z, f = sqrtf(dx * dx + dz * dz);
			if (f > 12.0f)
			{
				const float fSpeed = f < 80.0f ? 0.5f : 1.0f, a = atan2f(dx, dz) - fYaw;
				pCtrl->lx = PadBot_Axis(sinf(a) * fSpeed);
				pCtrl->ly = PadBot_Axis(-cosf(a) * fSpeed);
			}
		}
		if (l.nLook)
		{
			LTVector vTo(l.aLook[0], l.aLook[1], l.aLook[2]);
			float f;
			bool bFire = false, bTalk = false;
			if (l.nLook == 6)
			{
				static float s_fMoved;
				static int s_nSide;
				LTVector vHim = v;
				if (l.aHim[0])
					PadBot_Enemy(v, 1e9f, &vHim, &f, l.aHim);
				if (!PadBot_Enemy(vHim, l.fEnemy, &vTo, &f, l.aWho))
				{
					g_nNolf2Fire = 0;
					return;
				}
				f = (vTo - v).Mag();
				bFire = f < 700.0f && PadBot_Sees(vTo) && !PadBot_Between(v, vTo, l.aWho);
				// Out of sight, or in sight and still there: another side of it
				if (fTotal - s_fMoved > (bFire ? 9.0f : 0.8f))
				{
					char a[80];
					LTVector vNew;
					bool bRoom = false;
					for (int i = 0; i < 16 && !bRoom; i++)
					{
						// Facing it already when there is room for that
						const float t = fYaw + 3.14159f + 0.785398f * (float)((i + (bFire ? ++s_nSide : 0)) * 3), r = i < 8 ? 90.0f : 60.0f;
						vNew = LTVector(vTo.x + r * sinf(t), vTo.y + 8.0f, vTo.z + r * cosf(t));
						bRoom = PadBot_Room(vTo, vNew);
					}
					if (!bRoom)
						return;
					snprintf(a, sizeof(a), "SetPos %.0f %.0f %.0f", vNew.x, vNew.y, vNew.z);
					nolf2_log("script: %.1f s, hunting, from %.0f away: %s", fTotal, f, a);
					g_pLTClient->RunConsoleString(a);
					s_fMoved = fTotal;
				}
				vTo.y += 20.0f;
			}
			else if (l.nLook >= 2)
			{
				bool bShoot = l.nLook >= 4 && PadBot_Enemy(v, l.fEnemy, &vTo, &f, l.aWho, true);
				if (!bShoot && !PadBot_Enemy(v, l.nLook >= 4 ? 1e9f : l.fEnemy, &vTo, &f, l.aWho))
					return;
				bFire = bShoot;
				// Not through the one defended
				LTVector vHim;
				float fHim;
				if (bShoot && PadBot_Enemy(v, 1e9f, &vHim, &fHim, l.aWho))
				{
					const LTVector vLine = vTo - v, vOff = vHim - v;
					float t = vOff.Dot(vLine) / vLine.Dot(vLine);
					t = t < 0.0f ? 0.0f : t > 1.0f ? 1.0f : t;
					bFire = (vOff - vLine * t).Mag() > 50.0f;
				}
				if (l.nLook == 5)
					bTalk = !bFire && PadBot_Beside(v, bShoot ? vHim : vTo, f, fTotal, bShoot ? 0.7f : 4.0f) && !bShoot;
				vTo.y += l.nLook == 2 || bShoot ? 20.0f : 42.0f;		// the chest, the face
				if (l.nLook >= 3 && !bShoot && f > 70.0f)
				{
					const float fSpeed = f < 130.0f ? 0.5f : 1.0f, a = atan2f(vTo.x - v.x, vTo.z - v.z) - fYaw;
					pCtrl->lx = PadBot_Axis(sinf(a) * fSpeed);
					pCtrl->ly = PadBot_Axis(-cosf(a) * fSpeed);
				}
			}
			LTVector vEye;
			g_pLTClient->GetObjectPos(g_pPlayerMgr->GetCamera(), &vEye);
			const LTVector d = vTo - vEye;
			float fTurn = atan2f(d.x, d.z) - fYaw;
			fTurn -= 6.2831853f * floorf(fTurn / 6.2831853f + 0.5f);
			const float fTilt = -atan2f(d.y, sqrtf(d.x * d.x + d.z * d.z)) - g_pPlayerMgr->GetPitch();
			// The stick's response is a curve past a dead zone: the square root undoes it
			const float fErr = sqrtf(fTurn * fTurn + fTilt * fTilt);
			static int s_nFire;		// pressed and let go, for weapons that fire once a press
			// The buttons are another module's to read (vita_padscript.h)
			g_nNolf2Fire = (bFire && fErr < 0.08f && (++s_nFire & 15) < 8 ? 1 : 0) | (bTalk ? 2 : 0);
			if (fErr > 0.01f)
			{
				float fPush = 0.17f + sqrtf(fErr) * 0.8f;
				if (fPush > 1.0f)
					fPush = 1.0f;
				pCtrl->rx = PadBot_Axis(fTurn / fErr * fPush);
				pCtrl->ry = PadBot_Axis(fTilt / fErr * fPush);
			}
		}
	}
