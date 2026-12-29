#ifndef THREE_TRIANGULATE_H
#define THREE_TRIANGULATE_H
#include <stdlib.h>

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

static int polygon_ring(Corner *p, int start, zx_value points, int hole) {
  int n = (int)u_length(points), left = start;
  int forward = zxv_truth(signed_area(zxv_boolean(1), zxv_list(points))) == hole;
  for (int i = 0; i < n; i++) {
    zx_value v = u_at(points, i);
    int k = start + i;
    p[k].id = k;
    p[k].x = u_num(v, "x");
    p[k].y = u_num(v, "y");
    p[k].prev = start + (i + (forward ? n - 1 : 1)) % n;
    p[k].next = start + (i + (forward ? 1 : n - 1)) % n;
    if (left_of(p[k], p[left])) {
      left = k;
    }
  }
  return hole ? left : forward ? start + n - 1 : start;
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

static zx_value triangulate_shape(zx_value unused, zx_value args) {
  (void)unused;
  zx_value contour = u_at(args, 0), holes = u_at(args, 1), faces = zxv_array();
  size_t count = u_length(holes), total = 0;
  for (size_t i = 0; i <= count; i++) {
    zx_value ring = i ? u_at(holes, i - 1) : contour;
    size_t n = u_length(ring);
    if (n > 2 && zxv_truth(zxv_method1(u_at(ring, n - 1), "equals", u_at(ring, 0)))) {
      zxv_method0(ring, "pop");
      n--;
    }
    total += n;
  }
  if (u_length(contour) < 3) {
    return faces;
  }
  if (total + 2 * count > 2147483647) {
    zxv_throw(zxv_range_error(zxv_string("Too many polygon vertices")));
  }
  Corner *p = calloc(total + 2 * count, sizeof(Corner));
  int *left = calloc(count + 1, sizeof(int));
  if (!p || !left) {
    free(p);
    free(left);
    zxv_throw(zxv_error(zxv_string("Cannot allocate polygon rings")));
  }
  int outer = polygon_ring(p, 0, contour, 0), offset = (int)u_length(contour),
      rings = 0;
  for (size_t i = 0; i < count; i++) {
    zx_value ring = u_at(holes, i);
    int n = (int)u_length(ring);
    if (n) {
      int slot = rings++, h = polygon_ring(p, offset, ring, 1);
      while (slot && left_of(p[h], p[left[slot - 1]])) {
        left[slot] = left[slot - 1];
        slot--;
      }
      left[slot] = h;
    }
    offset += n;
  }
  for (int i = 0; i < rings; i++) {
    outer = bridge_ring(p, outer, left[i], offset + 2 * i);
  }
  int k = outer, stop = k;
  while (p[k].next != p[k].prev) {
    int a = p[k].prev, c = p[k].next;
    if (can_clip(p, k)) {
      u_push(faces,
             zxv_list(zxv_number(p[a].id), zxv_number(p[k].id), zxv_number(p[c].id)));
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
          break;
        }
        p[a].next = c;
        p[c].prev = a;
        k = stop = c;
      }
    }
  }
  free(left);
  free(p);
  return faces;
}
#endif
