#ifndef THREE_ROTATION_BASIS_H
#define THREE_ROTATION_BASIS_H

// The renderer's ZxQuatf narrows to float. Three's public matrices require
// double precision, r180's diagonal tie order, and signed scale on X.
static void basis_quaternion(double *q, XYZ x, XYZ y, XYZ z) {
  double trace = x.x + y.y + z.z;
  double dx = y.z - z.y, dy = z.x - x.z, dz = x.y - y.x;
  if (trace > 0) {
    double h = .5 / sqrt(trace + 1);
    q[0] = dx * h;
    q[1] = dy * h;
    q[2] = dz * h;
    q[3] = .25 / h;
    return;
  }
  double xy = x.y + y.x, xz = x.z + z.x, yz = y.z + z.y;
  if (x.x > y.y && x.x > z.z) {
    double s = 2 * sqrt(1 + x.x - y.y - z.z);
    q[0] = .25 * s;
    q[1] = xy / s;
    q[2] = xz / s;
    q[3] = dx / s;
  } else if (y.y > z.z) {
    double s = 2 * sqrt(1 + y.y - x.x - z.z);
    q[0] = xy / s;
    q[1] = .25 * s;
    q[2] = yz / s;
    q[3] = dy / s;
  } else {
    double s = 2 * sqrt(1 + z.z - x.x - y.y);
    q[0] = xz / s;
    q[1] = yz / s;
    q[2] = .25 * s;
    q[3] = dz / s;
  }
}

static void compose_basis(zx_value out, XYZ p, const double *q, XYZ scale) {
  double x = q[0], y = q[1], z = q[2], w = q[3];
  double xx = x * (x + x), xy = x * (y + y), xz = x * (z + z), yy = y * (y + y),
         yz = y * (z + z), zz = z * (z + z);
  double wx = w * (x + x), wy = w * (y + y), wz = w * (z + z);
  double values[] = {(1 - (yy + zz)) * scale.x,
                     (xy + wz) * scale.x,
                     (xz - wy) * scale.x,
                     0,
                     (xy - wz) * scale.y,
                     (1 - (xx + zz)) * scale.y,
                     (yz + wx) * scale.y,
                     0,
                     (xz + wy) * scale.z,
                     (yz - wx) * scale.z,
                     (1 - (xx + yy)) * scale.z,
                     0,
                     p.x,
                     p.y,
                     p.z,
                     1};
  fill4(out, values);
}

static void split_basis(zx_value self, zx_value args) {
  zx_value e = u_get(self, "elements"), rotation = u_at(args, 1);
  XYZ x = basis_column(e, 0), y = basis_column(e, 4), z = basis_column(e, 8);
  XYZ scale = xyz(len3(x), len3(y), len3(z));
  if (eliminate(e, 4, 0) < 0) {
    scale.x = -scale.x;
  }
  double q[4];
  basis_quaternion(q, scale3(x, 1 / scale.x), scale3(y, 1 / scale.y),
                   scale3(z, 1 / scale.z));
  put3(u_at(args, 0), basis_column(e, 12));
  put3(rotation, xyz(q[0], q[1], q[2]));
  u_number(rotation, "w", q[3]);
  put3(u_at(args, 2), scale);
}
#endif
