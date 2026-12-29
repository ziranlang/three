#ifndef THREE_TRIANGULATE_H
#define THREE_TRIANGULATE_H
#include <stdlib.h>
#include <float.h>

/* A ring has a link in each direction, separate from its public vertex index.
 * Joining a hole duplicates two links without adding any input vertices. */
typedef struct {
  double x, y;
  int id, prev, next;
} Corner;

static double turn2(Corner a, Corner b, Corner c) {
  return (b.x - a.x) * (c.y - a.y) - (b.y - a.y) * (c.x - a.x);
}

static int left_of(Corner a, Corner b) {
  return a.x < b.x || (a.x == b.x && a.y < b.y);
}

/* Link the outside counterclockwise and holes clockwise. Preserve the input
 * indices so that callers can use their original vertex buffers. */
static double polygon_ring(Corner *p, int start, int n, int hole, int *entry) {
  double area = 0;
  int left = start;
  for (int i = 0; i < n; i++) {
    int k = start + i, j = start + (i + 1) % n;
    area += p[k].x * p[j].y - p[j].x * p[k].y;
    if (left_of(p[k], p[left])) {
      left = k;
    }
  }
  int forward = (area < 0) == hole;
  for (int i = 0; i < n; i++) {
    int k = start + i;
    p[k].id = k;
    p[k].prev = start + (i + (forward ? n - 1 : 1)) % n;
    p[k].next = start + (i + (forward ? 1 : n - 1)) % n;
  }
  *entry = hole ? left : forward ? start + n - 1 : start;
  return area;
}

static void insert_hole(const Corner *p, int *left, int slot, int h) {
  while (slot && left_of(p[h], p[left[slot - 1]])) {
    left[slot] = left[slot - 1];
    slot--;
  }
  left[slot] = h;
}

static int inside_ear(Corner a, Corner b, Corner c, Corner v) {
  return turn2(a, b, v) >= 0 && turn2(b, c, v) >= 0 && turn2(c, a, v) >= 0;
}

/* Shoot a horizontal ray from the hole's leftmost corner. A reflex corner
 * inside the bridge triangle can shorten the cut in a concave outline. */
static int bridge_ring(Corner *p, int outer, int hole, int spare) {
  Corner h = p[hole];
  int k = outer, anchor = -1;
  double nearest = -DBL_MAX;
  do {
    int j = p[k].next;
    Corner a = p[k], b = p[j];
    if (a.y >= h.y && b.y <= h.y && a.y > b.y) {
      double x = a.x + (h.y - a.y) * (b.x - a.x) / (b.y - a.y);
      if (x <= h.x && x > nearest) {
        nearest = x;
        anchor = a.x < b.x ? k : j;
      }
    }
    k = j;
  } while (k != outer);
  if (anchor < 0) {
    return outer;
  }
  Corner end = p[anchor], hit = h;
  hit.x = nearest;
  double slope = DBL_MAX;
  do {
    Corner v = p[k];
    if (v.x >= end.x && v.x < h.x &&
        (end.y < h.y ? inside_ear(h, hit, end, v) : inside_ear(hit, h, end, v))) {
      double angle = fabs(v.y - h.y) / (h.x - v.x);
      if (angle < slope || (angle == slope && v.x > p[anchor].x)) {
        slope = angle;
        anchor = k;
      }
    }
    k = v.next;
  } while (k != outer);
  int back = spare + 1;
  p[spare] = p[anchor];
  p[back] = h;
  p[p[anchor].next].prev = spare;
  p[spare].prev = back;
  p[back].next = spare;
  p[h.prev].next = back;
  p[anchor].next = hole;
  p[hole].prev = anchor;
  return hole;
}

static int can_clip(Corner *p, int k) {
  Corner b = p[k], a = p[b.prev], c = p[b.next];
  if (turn2(a, b, c) <= 0) {
    return 0;
  }
  for (int j = c.next; j != b.prev; j = p[j].next) {
    Corner v = p[j];
    if ((v.x != a.x || v.y != a.y) && turn2(p[v.prev], v, p[v.next]) <= 0 &&
        inside_ear(a, b, c, v)) {
      return 0;
    }
  }
  return 1;
}

/* The caller reserves two spare corners per hole. A negative top requests
 * ShapeUtils face triples, otherwise emit flat mesh indices for the cap(s). */
static int clip_polygon(Corner *p, int outer, int offset, const int *left, int rings,
                        zx_value faces, int top) {
  for (int i = 0; i < rings; i++) {
    outer = bridge_ring(p, outer, left[i], offset + 2 * i);
  }
  int k = outer, stop = k;
  while (p[k].next != p[k].prev) {
    int a = p[k].prev, c = p[k].next;
    if (can_clip(p, k)) {
      int x = p[a].id, y = p[k].id, z = p[c].id;
      if (top < 0) {
        u_push(faces, zxv_list(zxv_number(x), zxv_number(y), zxv_number(z)));
      } else {
        u_push(faces, zxv_number(top + x));
        u_push(faces, zxv_number(top + y));
        u_push(faces, zxv_number(top + z));
        if (top) {
          u_push(faces, zxv_number(z));
          u_push(faces, zxv_number(y));
          u_push(faces, zxv_number(x));
        }
      }
      p[a].next = c;
      p[c].prev = a;
      k = stop = p[c].next;
    } else {
      k = c;
      if (k == stop) {
        while (turn2(p[p[k].prev], p[k], p[p[k].next]) != 0) {
          k = p[k].next;
          if (k == stop) {
            break;
          }
        }
        a = p[k].prev;
        c = p[k].next;
        if (turn2(p[a], p[k], p[c]) != 0) {
          return 0;
        }
        p[a].next = c;
        p[c].prev = a;
        k = stop = c;
      }
    }
  }
  return 1;
}
#endif
