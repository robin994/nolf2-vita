#!/usr/bin/env python3
"""Writes docs/report.html, the port's state for its reader, from
docs/stato.json (the only file to edit). Usage: python3 -I tools/report.py"""
import datetime
import html
import json
import os

ROOT = os.path.dirname(os.path.dirname(os.path.abspath(__file__)))
E = html.escape
CSS = """
:root{--bg:#faf9f6;--ink:#22252a;--dim:#686d75;--line:#dcdad3;--ok:#22713f;--mid:#97600a;--bad:#ad2f2a;--none:#7a7f87}
@media(prefers-color-scheme:dark){:root{--bg:#17191c;--ink:#e6e4de;--dim:#a0a5ad;--line:#33373d;--ok:#6cc48a;--mid:#dda64a;--bad:#ec8580;--none:#8b9099}}
body{background:var(--bg);color:var(--ink);font:16px/1.55 system-ui,sans-serif;max-width:60rem;margin:0 auto;padding:2.5rem 1.25rem 4rem}
h1{font-size:1.9rem;margin:0}h2{font-size:1.2rem;margin:2.6rem 0 .7rem}p{max-width:46rem}.dim{color:var(--dim)}
table{border-collapse:collapse;width:100%}th,td{text-align:left;vertical-align:top;padding:.5rem .9rem .5rem 0;border-bottom:1px solid var(--line)}
th{font-size:.85rem;color:var(--dim);font-weight:600}td:nth-child(2){white-space:nowrap}
.wrap{overflow-x:auto}.ok{color:var(--ok)}.mid{color:var(--mid)}.bad{color:var(--bad)}.none{color:var(--none)}.s{font-weight:600}
.lv{display:grid;grid-template-columns:repeat(auto-fill,minmax(8.5rem,1fr));gap:0 1.2rem;padding:0;list-style:none}
.lv li{border-bottom:1px solid var(--line);padding:.3rem 0;display:flex;justify-content:space-between}li{margin:.25rem 0}
"""
CLASS = {"fatto": "ok", "in corso": "mid", "parziale": "mid", "da fare": "none", "ok": "ok", "crash": "bad"}


def state(s):
    return f'<span class="s {CLASS.get(s, "mid")}">{E(s)}</span>'


def table(head, rows):
    return ('<div class="wrap"><table><tr>' + "".join(f"<th>{E(h)}</th>" for h in head) + "</tr>"
            + "".join("<tr>" + "".join(f"<td>{c}</td>" for c in r) + "</tr>" for r in rows) + "</table></div>")


def main():
    with open(os.path.join(ROOT, "docs", "stato.json"), encoding="utf-8") as f:
        d = json.load(f)
    parts, lv = d["parti"], d["livelli"]
    n = {s: sum(p[1] == s for p in parts) for s in ("fatto", "in corso", "parziale", "da fare")}
    ok = sum(v["vita3k"] == "ok" for v in lv.values())
    vita = sum(v["vita"] == "ok" for v in lv.values())
    done = sum(v.get("completato", False) for v in lv.values())
    out = [f'<!DOCTYPE html><html lang="it"><head><meta charset="utf-8"><meta name="viewport" content="width=device-width,initial-scale=1">'
           f"<title>NOLF 2 per PS Vita: stato del port</title><style>{CSS}</style></head><body>",
           "<h1>NOLF 2 per PS Vita: stato del port</h1>",
           f'<p class="dim">Aggiornato il {datetime.datetime.now():%d/%m/%Y alle %H:%M}</p>',
           f"<p>Delle {len(parts)} parti del port, {n['fatto']} sono fatte, {n['in corso'] + n['parziale']} sono avviate e {n['da fare']} da iniziare. "
           f"Su Vita3K {ok} livelli su {len(lv)} si caricano e girano per 45 secondi; sulla Vita ne sono stati provati {vita}. "
           f"Livelli completati giocando: {done}.</p>",
           "<h2>Parti del port</h2>", table(["Parte", "Stato", "Note"], [[E(a), state(b), E(c)] for a, b, c in parts]),
           "<h2>Livelli</h2>",
           '<p class="dim">«ok» vuol dire caricato e in gioco per 45 secondi su Vita3K, non completato. «Vita» segna quelli provati anche sulla console.</p><ul class="lv">']
    for k, v in sorted(lv.items()):
        s = "completato" if v.get("completato") else v["vita3k"] + (" + Vita" if v["vita"] == "ok" else "")
        out.append(f'<li title="{E(v["nota"])}">{E(k)} <span class="{CLASS.get(v["vita3k"], "none")}">{E(s)}</span></li>')
    out += ["</ul>", "<h2>Prestazioni misurate sulla Vita</h2>", table(["Livello", "Risultato", "Condizioni"], [[E(x) for x in r] for r in d["prestazioni"]]),
            "<h2>Problemi</h2>", table(["Problema", "Stato", "Causa o effetto"], [[E(x) for x in r] for r in d["problemi"]]),
            "<h2>Punti aperti</h2><ul>" + "".join(f"<li>{E(x)}</li>" for x in d["aperti"]) + "</ul>",
            "<h2>Piano</h2><ol>" + "".join(f"<li>{E(x)}</li>" for x in d["piano"]) + "</ol>",
            "<h2>Diario</h2>", table(["Data", "Cosa"], [[E(a), f'<span style="white-space:normal">{E(b)}</span>'] for a, b in d["diario"]]), "</body></html>"]
    with open(os.path.join(ROOT, "docs", "report.html"), "w", encoding="utf-8") as f:
        f.write("\n".join(out))


main()
