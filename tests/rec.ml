# records: fields, constructors, copies, pointers, results, lists
rec V x:f y:f
rec Seg a:V b:V tag:[4]u8
rec N v:i next:*N

add p:V q:V = V(p.x+q.x p.y+q.y)
len2 p:V = p.x*p.x + p.y*p.y
mid s:*Seg = V((s.a.x+s.b.x)/2 (s.a.y+s.b.y)/2)

push l:*N v =
  n:*N = malloc sz(N)
  n.v = v
  n.next = l
  n

main =
  a = V(1 2)
  b = a
  b.x = 10
  pr a b add(a b) len2(V(3 4))
  s:Seg
  s.a = a
  s.b = V(3 6)
  s.tag[0] = 'h'
  s.tag[1] = 'i'
  pr mid(&s) s.tag sz(Seg) sz(V)
  l:*N = 0
  @ i 0..5: l = push(l i*i)
  t = 0
  p = l
  @ p
    t += p.v
    p = p.next
  pr t l.next.v
  vs:*V = malloc 3*sz(V)
  @ i 0..3: vs[i] = V(i i*2)
  pr vs[2] (vs+1).y
  z:V
  pr z
