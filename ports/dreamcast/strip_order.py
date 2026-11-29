"""Triangle lists laid out as strips (AI-assisted), ISC.

strip_order(flat) reorders a triangle list (three indices a triangle) so that
strips follow one another: a greedy walk over shared edges from the triangles
with the fewest free neighbours. A triangle that continues the strip before it
starts with that triangle's last two indices (the strip's last two vertices)
and ends with its new vertex, which is how level_models.c finds the strips.
The triangles are the same ones; a continuation's rotation may reverse its
winding, which the skinned models (drawn with culling off) do not see.

Scenery (instance_pass.c) was tried the same way, its winding kept for the
single-sided materials: Sandover's instances went from 7.8 to 8.3 ms, the
strip tests costing more than the vertices they saved.
"""


def strip_order(flat):
    tris = [tuple(flat[k:k+3]) for k in range(0, len(flat), 3)]
    edge = {}
    for t, (a, b, c) in enumerate(tris):
        for e in ((a, b), (b, c), (c, a)):
            edge.setdefault(frozenset(e), []).append(t)
    used = [False]*len(tris)

    def free_neighbours(t):
        a, b, c = tris[t]
        return sum(1 for e in ((a, b), (b, c), (c, a)) for u in edge[frozenset(e)] if u != t and not used[u])

    out = []
    for start in sorted(range(len(tris)), key=free_neighbours):
        if used[start]:
            continue
        used[start] = True
        a, b, c = tris[start]
        best = None
        for first in ((a, b, c), (b, c, a), (c, a, b)):
            last, run, taken = list(first), [], set()
            while True:
                pair = last[-2:]
                nxt = next((u for u in edge.get(frozenset(pair), ()) if not used[u] and u not in taken), None)
                if nxt is None or len(set(pair)) != 2:
                    break
                new = [v for v in tris[nxt] if v not in pair]
                if len(new) != 1:
                    break
                run.append((pair[0], pair[1], new[0]))
                taken.add(nxt)
                last = [pair[0], pair[1], new[0]]
            if best is None or len(run) > len(best[1]):
                best = (first, run, taken)
        out.extend(best[0])
        for u in best[2]:
            used[u] = True
        for tri in best[1]:
            out.extend(tri)
    return out
