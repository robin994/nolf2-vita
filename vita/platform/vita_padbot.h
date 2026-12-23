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

	// The nearest living character but the player, within fMax
	CCharacterFX* PadBot_Enemy(const LTVector& vMe, float fMax, LTVector* pPos, float* pDist)
	{
		CSpecialFXList* pList = g_pGameClientShell->GetSFXMgr()->GetFXList(SFX_CHARACTER_ID);
		CCharacterFX* pBest = NULL;
		*pDist = fMax;
		for (int i = 0; pList && i < pList->GetSize(); i++)
		{
			CCharacterFX* p = (CCharacterFX*)(*pList)[i];
			if (!p || !p->GetServerObj() || p->GetServerObj() == g_pLTClient->GetClientObject() || p->m_cs.bIsPlayer)
				continue;
			LTVector v;
			g_pLTClient->GetObjectPos(p->GetServerObj(), &v);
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

	int PadBot_Count(IDList* p) { return p ? (int)p->m_IDArray.size() : -1; }

	void PadBot_Line(const PadScriptLine& l, SceCtrlData* pCtrl, float fTotal)
	{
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
				"objectives %d done %d optional %d intel %d, target \"%s\", nearest %.0f at %.0f %.0f %.0f%s",
				fTotal, (int)g_pInterfaceMgr->GetGameState(), v.x, v.y, v.z, g_pPlayerMgr->GetYaw(), g_pPlayerMgr->GetPitch(),
				(unsigned)s->GetHealth(), (unsigned)s->GetArmor(), s->GetCurrentWeapon(), s->GetCurrentAmmo(), (unsigned)s->GetCurrentAmmoCount(),
				PadBot_Count(s->GetObjectives()), PadBot_Count(s->GetCompletedObjectives()), PadBot_Count(s->GetOptionalObjectives()),
				s->GetIntelList() ? (int)s->GetIntelList()->GetCount() : -1, pTarget ? pTarget->GetTargetString() : "",
				pEnemy ? fEnemy : -1.0f, vEnemy.x, vEnemy.y, vEnemy.z, pEnemy && pEnemy->IsUnconscious() ? " asleep" : "");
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
			if (l.nLook == 2)
			{
				if (!PadBot_Enemy(v, l.fEnemy, &vTo, &f))
					return;
				vTo.y += 20.0f;		// the chest
			}
			LTVector vEye;
			g_pLTClient->GetObjectPos(g_pPlayerMgr->GetCamera(), &vEye);
			const LTVector d = vTo - vEye;
			float fTurn = atan2f(d.x, d.z) - fYaw;
			fTurn -= 6.2831853f * floorf(fTurn / 6.2831853f + 0.5f);
			const float fTilt = -atan2f(d.y, sqrtf(d.x * d.x + d.z * d.z)) - g_pPlayerMgr->GetPitch();
			// The stick's response is a curve past a dead zone: the square root undoes it
			const float fErr = sqrtf(fTurn * fTurn + fTilt * fTilt);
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
