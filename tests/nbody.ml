# n bodies under gravity, leapfrog steps; the energy before and after
use std
rec B x:f y:f z:f vx:f vy:f vz:f m:f
energy b =
  e = 0.0
  @ i 0..b.n
    p = b[i]
    e += 0.5*p.m*(p.vx*p.vx + p.vy*p.vy + p.vz*p.vz)
    @ j i+1..b.n
      q = b[j]
      e -= p.m*q.m / sqrt((p.x-q.x)*(p.x-q.x) + (p.y-q.y)*(p.y-q.y) + (p.z-q.z)*(p.z-q.z))
  e
step b dt =
  @ i 0..b.n
    @ j i+1..b.n
      dx = b[i].x-b[j].x
      dy = b[i].y-b[j].y
      dz = b[i].z-b[j].z
      d2 = dx*dx + dy*dy + dz*dz
      mag = dt / (d2*sqrt(d2))
      b[i].vx -= dx*b[j].m*mag
      b[i].vy -= dy*b[j].m*mag
      b[i].vz -= dz*b[j].m*mag
      b[j].vx += dx*b[i].m*mag
      b[j].vy += dy*b[i].m*mag
      b[j].vz += dz*b[i].m*mag
  @ i 0..b.n
    b[i].x += dt*b[i].vx
    b[i].y += dt*b[i].vy
    b[i].z += dt*b[i].vz
b = mk B 5
@ i 0..5
  b[i] = B(i (i*i)%3 i/2.0 0.1*i -0.05*i 0.02 1+i*0.5)
pr energy(b)
@ s 0..1000: step b 0.001
pr energy(b) b[2]
