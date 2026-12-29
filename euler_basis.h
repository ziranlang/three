#ifndef THREE_EULER_BASIS_H
#define THREE_EULER_BASIS_H

// Express all six orders in the local (first, middle, last) frame. Odd
// permutations reverse handedness. Keep r180's product grouping so the
// resulting matrix can be compared without quantizing its entries.
static void euler_matrix(zx_value out, zx_value rotation) {
  int axes[3];
  double sign = euler_axes(u_get(rotation, "order"), axes);
  double angles[] = {u_num(rotation, "x"), u_num(rotation, "y"), u_num(rotation, "z")};
  double a = cos(angles[axes[0]]), b = sign * sin(angles[axes[0]]);
  double c = cos(angles[axes[1]]), d = sign * sin(angles[axes[1]]);
  double e = cos(angles[axes[2]]), f = sign * sin(angles[axes[2]]);
  double local[] = {c * e,
                    a * f + b * e * d,
                    b * f - a * e * d,
                    -c * f,
                    a * e - b * f * d,
                    b * e + a * f * d,
                    d,
                    -b * c,
                    a * c};
  double values[16] = {0};
  for (int col = 0; col < 3; col++) {
    for (int row = 0; row < 3; row++) {
      values[4 * axes[col] + axes[row]] = local[3 * col + row];
    }
  }
  values[15] = 1;
  fill4(out, values);
}

static zx_value extract_euler(zx_value out, zx_value elements, zx_value order) {
  int axes[3];
  double sign = euler_axes(order, axes);
  int i = axes[0], j = axes[1], k = axes[2];
  double middle = u_at_number(elements, 4 * k + i);
  double angles[3] = {0};
  angles[j] = asin(sign * limit3(middle, -1, 1));
  if (fabs(middle) < .9999999) {
    angles[i] = atan2(-sign * u_at_number(elements, 4 * k + j),
                      u_at_number(elements, 4 * k + k));
    angles[k] = atan2(-sign * u_at_number(elements, 4 * j + i),
                      u_at_number(elements, 4 * i + i));
  } else {
    // At gimbal lock the final rotation is absorbed by the first.
    angles[i] = atan2(sign * u_at_number(elements, 4 * j + k),
                      u_at_number(elements, 4 * j + j));
  }
  u_set(out, "order", order);
  return put3(out, xyz(angles[0], angles[1], angles[2]));
}
#endif
