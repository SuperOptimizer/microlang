# shortest path through a grid maze, BFS
use std
g = "#########\n#..#....#\n#.##.##.#\n#....#..#\n####.#.##\n#......E#\n#########"
w = 10
s = cs(g)
dist = mk i s.n
fill dist -1
q:[]i
push &q w+1
dist[w+1] = 0
h = 0
@ h < q.n
  c = q[h]
  h += 1
  @ d [1 -1 w -w]
    nb = c + d
    ? s[nb] != '#' && dist[nb] < 0:
      dist[nb] = dist[c] + 1
      push &q nb
e = find(s 'E')
pr dist[e] q.n
