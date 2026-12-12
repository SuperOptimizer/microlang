# primes below 100000 by the sieve of Eratosthenes, and a checksum
main =
  n = 100000
  s:*u8 = calloc n 1
  c = 0
  h = 0
  @ i 2..n
    ? s[i]: co
    c += 1
    h = h*31 + i
    j = i*i
    @ j<n
      s[j] = 1
      j += i
  pr c h
  free s
