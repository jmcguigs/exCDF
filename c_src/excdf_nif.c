/**
 * excdf_nif.c - Erlang NIF bindings for the netCDF C library.
 *
 * Wraps libnetcdf to provide Elixir with access to netCDF files.
 * Uses NIF resource objects to safely manage ncid file handles.
 */

#include <erl_nif.h>
#include <netcdf.h>
#include <string.h>
#include <stdlib.h>

/* ---------- resource type for open netCDF file handles ---------- */

typedef struct {
    int ncid;
    int closed;
} NcFile;

static ErlNifResourceType *NC_FILE_RES;

static void nc_file_dtor(ErlNifEnv *env, void *obj) {
    NcFile *f = (NcFile *)obj;
    if (!f->closed) {
        nc_close(f->ncid);
        f->closed = 1;
    }
}

/* ---------- helpers ---------- */

static ERL_NIF_TERM make_atom(ErlNifEnv *env, const char *name) {
    ERL_NIF_TERM atom;
    if (enif_make_existing_atom(env, name, &atom, ERL_NIF_LATIN1))
        return atom;
    return enif_make_atom(env, name);
}

static ERL_NIF_TERM make_ok(ErlNifEnv *env, ERL_NIF_TERM val) {
    return enif_make_tuple2(env, make_atom(env, "ok"), val);
}

static ERL_NIF_TERM make_error(ErlNifEnv *env, const char *reason) {
    return enif_make_tuple2(env, make_atom(env, "error"),
                            enif_make_string(env, reason, ERL_NIF_LATIN1));
}

static ERL_NIF_TERM make_nc_error(ErlNifEnv *env, int status) {
    return make_error(env, nc_strerror(status));
}

static int get_nc_file(ErlNifEnv *env, ERL_NIF_TERM arg, NcFile **out) {
    if (!enif_get_resource(env, arg, NC_FILE_RES, (void **)out))
        return 0;
    return 1;
}

/* Convert an Elixir nc_type atom to the C nc_type constant */
static int atom_to_nc_type(ErlNifEnv *env, ERL_NIF_TERM atom, nc_type *out) {
    char buf[32];
    if (!enif_get_atom(env, atom, buf, sizeof(buf), ERL_NIF_LATIN1))
        return 0;
    if (strcmp(buf, "byte") == 0)        { *out = NC_BYTE;   return 1; }
    if (strcmp(buf, "ubyte") == 0)       { *out = NC_UBYTE;  return 1; }
    if (strcmp(buf, "char") == 0)        { *out = NC_CHAR;   return 1; }
    if (strcmp(buf, "short") == 0)       { *out = NC_SHORT;  return 1; }
    if (strcmp(buf, "ushort") == 0)      { *out = NC_USHORT; return 1; }
    if (strcmp(buf, "int") == 0)         { *out = NC_INT;    return 1; }
    if (strcmp(buf, "uint") == 0)        { *out = NC_UINT;   return 1; }
    if (strcmp(buf, "int64") == 0)       { *out = NC_INT64;  return 1; }
    if (strcmp(buf, "uint64") == 0)      { *out = NC_UINT64; return 1; }
    if (strcmp(buf, "float") == 0)       { *out = NC_FLOAT;  return 1; }
    if (strcmp(buf, "double") == 0)      { *out = NC_DOUBLE; return 1; }
    if (strcmp(buf, "string") == 0)      { *out = NC_STRING; return 1; }
    return 0;
}

static ERL_NIF_TERM nc_type_to_atom(ErlNifEnv *env, nc_type t) {
    switch (t) {
        case NC_BYTE:   return make_atom(env, "byte");
        case NC_UBYTE:  return make_atom(env, "ubyte");
        case NC_CHAR:   return make_atom(env, "char");
        case NC_SHORT:  return make_atom(env, "short");
        case NC_USHORT: return make_atom(env, "ushort");
        case NC_INT:    return make_atom(env, "int");
        case NC_UINT:   return make_atom(env, "uint");
        case NC_INT64:  return make_atom(env, "int64");
        case NC_UINT64: return make_atom(env, "uint64");
        case NC_FLOAT:  return make_atom(env, "float");
        case NC_DOUBLE: return make_atom(env, "double");
        case NC_STRING: return make_atom(env, "string");
        default:        return make_atom(env, "unknown");
    }
}

/* ---------- File operations ---------- */

/* open(path, mode) -> {:ok, ref} | {:error, reason} */
static ERL_NIF_TERM nif_open(ErlNifEnv *env, int argc, const ERL_NIF_TERM argv[]) {
    char path[4096];
    char mode_str[16];

    if (!enif_get_string(env, argv[0], path, sizeof(path), ERL_NIF_LATIN1))
        return enif_make_badarg(env);
    if (!enif_get_atom(env, argv[1], mode_str, sizeof(mode_str), ERL_NIF_LATIN1))
        return enif_make_badarg(env);

    int omode;
    if (strcmp(mode_str, "read") == 0)
        omode = NC_NOWRITE;
    else if (strcmp(mode_str, "write") == 0)
        omode = NC_WRITE;
    else
        return enif_make_badarg(env);

    int ncid;
    int status = nc_open(path, omode, &ncid);
    if (status != NC_NOERR)
        return make_nc_error(env, status);

    NcFile *res = enif_alloc_resource(NC_FILE_RES, sizeof(NcFile));
    res->ncid = ncid;
    res->closed = 0;
    ERL_NIF_TERM ref = enif_make_resource(env, res);
    enif_release_resource(res);
    return make_ok(env, ref);
}

/* create(path, mode) -> {:ok, ref} | {:error, reason} */
static ERL_NIF_TERM nif_create(ErlNifEnv *env, int argc, const ERL_NIF_TERM argv[]) {
    char path[4096];
    char mode_str[32];

    if (!enif_get_string(env, argv[0], path, sizeof(path), ERL_NIF_LATIN1))
        return enif_make_badarg(env);
    if (!enif_get_atom(env, argv[1], mode_str, sizeof(mode_str), ERL_NIF_LATIN1))
        return enif_make_badarg(env);

    int cmode;
    if (strcmp(mode_str, "classic") == 0)
        cmode = NC_CLOBBER;
    else if (strcmp(mode_str, "classic64") == 0)
        cmode = NC_CLOBBER | NC_64BIT_OFFSET;
    else if (strcmp(mode_str, "netcdf4") == 0)
        cmode = NC_CLOBBER | NC_NETCDF4;
    else if (strcmp(mode_str, "netcdf4_classic") == 0)
        cmode = NC_CLOBBER | NC_NETCDF4 | NC_CLASSIC_MODEL;
    else
        return enif_make_badarg(env);

    int ncid;
    int status = nc_create(path, cmode, &ncid);
    if (status != NC_NOERR)
        return make_nc_error(env, status);

    NcFile *res = enif_alloc_resource(NC_FILE_RES, sizeof(NcFile));
    res->ncid = ncid;
    res->closed = 0;
    ERL_NIF_TERM ref = enif_make_resource(env, res);
    enif_release_resource(res);
    return make_ok(env, ref);
}

/* close(ref) -> :ok | {:error, reason} */
static ERL_NIF_TERM nif_close(ErlNifEnv *env, int argc, const ERL_NIF_TERM argv[]) {
    NcFile *f;
    if (!get_nc_file(env, argv[0], &f))
        return enif_make_badarg(env);
    if (f->closed)
        return make_atom(env, "ok");

    int status = nc_close(f->ncid);
    if (status != NC_NOERR)
        return make_nc_error(env, status);

    f->closed = 1;
    return make_atom(env, "ok");
}

/* sync(ref) -> :ok | {:error, reason} */
static ERL_NIF_TERM nif_sync(ErlNifEnv *env, int argc, const ERL_NIF_TERM argv[]) {
    NcFile *f;
    if (!get_nc_file(env, argv[0], &f))
        return enif_make_badarg(env);
    if (f->closed)
        return make_error(env, "file closed");

    int status = nc_sync(f->ncid);
    if (status != NC_NOERR)
        return make_nc_error(env, status);
    return make_atom(env, "ok");
}

/* ---------- Dimension operations ---------- */

/* def_dim(ref, name, len) -> {:ok, dimid} | {:error, reason} */
static ERL_NIF_TERM nif_def_dim(ErlNifEnv *env, int argc, const ERL_NIF_TERM argv[]) {
    NcFile *f;
    char name[NC_MAX_NAME + 1];
    long len;

    if (!get_nc_file(env, argv[0], &f))
        return enif_make_badarg(env);
    if (f->closed)
        return make_error(env, "file closed");
    if (!enif_get_string(env, argv[1], name, sizeof(name), ERL_NIF_LATIN1))
        return enif_make_badarg(env);

    /* len == 0 means unlimited */
    char atom_buf[16];
    if (enif_get_atom(env, argv[2], atom_buf, sizeof(atom_buf), ERL_NIF_LATIN1) &&
        strcmp(atom_buf, "unlimited") == 0) {
        len = NC_UNLIMITED;
    } else if (!enif_get_long(env, argv[2], &len)) {
        return enif_make_badarg(env);
    }

    int dimid;
    int status = nc_def_dim(f->ncid, name, (size_t)len, &dimid);
    if (status != NC_NOERR)
        return make_nc_error(env, status);
    return make_ok(env, enif_make_int(env, dimid));
}

/* inq_dim(ref, dimid) -> {:ok, {name, len}} | {:error, reason} */
static ERL_NIF_TERM nif_inq_dim(ErlNifEnv *env, int argc, const ERL_NIF_TERM argv[]) {
    NcFile *f;
    int dimid;

    if (!get_nc_file(env, argv[0], &f))
        return enif_make_badarg(env);
    if (f->closed)
        return make_error(env, "file closed");
    if (!enif_get_int(env, argv[1], &dimid))
        return enif_make_badarg(env);

    char name[NC_MAX_NAME + 1];
    size_t len;
    int status = nc_inq_dim(f->ncid, dimid, name, &len);
    if (status != NC_NOERR)
        return make_nc_error(env, status);

    return make_ok(env, enif_make_tuple2(env,
        enif_make_string(env, name, ERL_NIF_LATIN1),
        enif_make_long(env, (long)len)));
}

/* inq_dimids(ref) -> {:ok, [dimid]} | {:error, reason} */
static ERL_NIF_TERM nif_inq_dimids(ErlNifEnv *env, int argc, const ERL_NIF_TERM argv[]) {
    NcFile *f;
    if (!get_nc_file(env, argv[0], &f))
        return enif_make_badarg(env);
    if (f->closed)
        return make_error(env, "file closed");

    int ndims;
    int status = nc_inq_ndims(f->ncid, &ndims);
    if (status != NC_NOERR)
        return make_nc_error(env, status);

    int *dimids = malloc(sizeof(int) * ndims);
    if (!dimids)
        return make_error(env, "out of memory");

    /* Build list from nc_inq_dim calls — dimids are 0..ndims-1 in classic model */
    ERL_NIF_TERM list = enif_make_list(env, 0);
    for (int i = ndims - 1; i >= 0; i--) {
        list = enif_make_list_cell(env, enif_make_int(env, i), list);
    }
    free(dimids);
    return make_ok(env, list);
}

/* ---------- Variable operations ---------- */

/* def_var(ref, name, type, dimids) -> {:ok, varid} | {:error, reason} */
static ERL_NIF_TERM nif_def_var(ErlNifEnv *env, int argc, const ERL_NIF_TERM argv[]) {
    NcFile *f;
    char name[NC_MAX_NAME + 1];
    nc_type xtype;

    if (!get_nc_file(env, argv[0], &f))
        return enif_make_badarg(env);
    if (f->closed)
        return make_error(env, "file closed");
    if (!enif_get_string(env, argv[1], name, sizeof(name), ERL_NIF_LATIN1))
        return enif_make_badarg(env);
    if (!atom_to_nc_type(env, argv[2], &xtype))
        return enif_make_badarg(env);

    unsigned int ndims;
    if (!enif_get_list_length(env, argv[3], &ndims))
        return enif_make_badarg(env);

    int *dimids = malloc(sizeof(int) * ndims);
    if (!dimids)
        return make_error(env, "out of memory");

    ERL_NIF_TERM head, tail = argv[3];
    for (unsigned int i = 0; i < ndims; i++) {
        if (!enif_get_list_cell(env, tail, &head, &tail) ||
            !enif_get_int(env, head, &dimids[i])) {
            free(dimids);
            return enif_make_badarg(env);
        }
    }

    int varid;
    int status = nc_def_var(f->ncid, name, xtype, (int)ndims, dimids, &varid);
    free(dimids);
    if (status != NC_NOERR)
        return make_nc_error(env, status);
    return make_ok(env, enif_make_int(env, varid));
}

/* inq_var(ref, varid) -> {:ok, {name, type, dimids}} */
static ERL_NIF_TERM nif_inq_var(ErlNifEnv *env, int argc, const ERL_NIF_TERM argv[]) {
    NcFile *f;
    int varid;

    if (!get_nc_file(env, argv[0], &f))
        return enif_make_badarg(env);
    if (f->closed)
        return make_error(env, "file closed");
    if (!enif_get_int(env, argv[1], &varid))
        return enif_make_badarg(env);

    char name[NC_MAX_NAME + 1];
    nc_type xtype;
    int ndims;
    int status = nc_inq_var(f->ncid, varid, name, &xtype, &ndims, NULL, NULL);
    if (status != NC_NOERR)
        return make_nc_error(env, status);

    int *dimids = malloc(sizeof(int) * ndims);
    if (!dimids)
        return make_error(env, "out of memory");
    status = nc_inq_var(f->ncid, varid, NULL, NULL, NULL, dimids, NULL);
    if (status != NC_NOERR) {
        free(dimids);
        return make_nc_error(env, status);
    }

    ERL_NIF_TERM dimid_list = enif_make_list(env, 0);
    for (int i = ndims - 1; i >= 0; i--)
        dimid_list = enif_make_list_cell(env, enif_make_int(env, dimids[i]), dimid_list);
    free(dimids);

    return make_ok(env, enif_make_tuple3(env,
        enif_make_string(env, name, ERL_NIF_LATIN1),
        nc_type_to_atom(env, xtype),
        dimid_list));
}

/* inq_varids(ref) -> {:ok, [varid]} */
static ERL_NIF_TERM nif_inq_varids(ErlNifEnv *env, int argc, const ERL_NIF_TERM argv[]) {
    NcFile *f;
    if (!get_nc_file(env, argv[0], &f))
        return enif_make_badarg(env);
    if (f->closed)
        return make_error(env, "file closed");

    int nvars;
    int status = nc_inq_nvars(f->ncid, &nvars);
    if (status != NC_NOERR)
        return make_nc_error(env, status);

    ERL_NIF_TERM list = enif_make_list(env, 0);
    for (int i = nvars - 1; i >= 0; i--)
        list = enif_make_list_cell(env, enif_make_int(env, i), list);
    return make_ok(env, list);
}

/* inq_varid(ref, name) -> {:ok, varid} */
static ERL_NIF_TERM nif_inq_varid(ErlNifEnv *env, int argc, const ERL_NIF_TERM argv[]) {
    NcFile *f;
    char name[NC_MAX_NAME + 1];

    if (!get_nc_file(env, argv[0], &f))
        return enif_make_badarg(env);
    if (f->closed)
        return make_error(env, "file closed");
    if (!enif_get_string(env, argv[1], name, sizeof(name), ERL_NIF_LATIN1))
        return enif_make_badarg(env);

    int varid;
    int status = nc_inq_varid(f->ncid, name, &varid);
    if (status != NC_NOERR)
        return make_nc_error(env, status);
    return make_ok(env, enif_make_int(env, varid));
}

/* ---------- Data read/write ---------- */

/* Helper: compute total element count from dimension lengths */
static int get_var_shape(int ncid, int varid, int *ndims_out, size_t **shape_out) {
    int ndims;
    int status = nc_inq_varndims(ncid, varid, &ndims);
    if (status != NC_NOERR) return status;

    int *dimids = malloc(sizeof(int) * ndims);
    size_t *shape = malloc(sizeof(size_t) * ndims);
    if (!dimids || !shape) {
        free(dimids); free(shape);
        return NC_ENOMEM;
    }

    status = nc_inq_vardimid(ncid, varid, dimids);
    if (status != NC_NOERR) {
        free(dimids); free(shape);
        return status;
    }

    for (int i = 0; i < ndims; i++) {
        status = nc_inq_dimlen(ncid, dimids[i], &shape[i]);
        if (status != NC_NOERR) {
            free(dimids); free(shape);
            return status;
        }
    }

    free(dimids);
    *ndims_out = ndims;
    *shape_out = shape;
    return NC_NOERR;
}

/* put_var(ref, varid, type_atom, flat_list_of_values) -> :ok | {:error, reason}
 * Writes the entire variable from a flat list. */
static ERL_NIF_TERM nif_put_var(ErlNifEnv *env, int argc, const ERL_NIF_TERM argv[]) {
    NcFile *f;
    int varid;
    nc_type xtype;

    if (!get_nc_file(env, argv[0], &f))
        return enif_make_badarg(env);
    if (f->closed)
        return make_error(env, "file closed");
    if (!enif_get_int(env, argv[1], &varid))
        return enif_make_badarg(env);
    if (!atom_to_nc_type(env, argv[2], &xtype))
        return enif_make_badarg(env);

    unsigned int nvals;
    if (!enif_get_list_length(env, argv[3], &nvals))
        return enif_make_badarg(env);

    int status;
    ERL_NIF_TERM head, tail = argv[3];

    switch (xtype) {
    case NC_DOUBLE: {
        double *data = malloc(sizeof(double) * nvals);
        if (!data) return make_error(env, "out of memory");
        for (unsigned int i = 0; i < nvals; i++) {
            if (!enif_get_list_cell(env, tail, &head, &tail) ||
                !enif_get_double(env, head, &data[i])) {
                /* try integer -> double promotion */
                long lval;
                if (enif_get_long(env, head, &lval)) {
                    data[i] = (double)lval;
                } else {
                    free(data);
                    return enif_make_badarg(env);
                }
            }
        }
        status = nc_put_var_double(f->ncid, varid, data);
        free(data);
        break;
    }
    case NC_FLOAT: {
        float *data = malloc(sizeof(float) * nvals);
        if (!data) return make_error(env, "out of memory");
        for (unsigned int i = 0; i < nvals; i++) {
            double dval;
            long lval;
            if (!enif_get_list_cell(env, tail, &head, &tail)) {
                free(data); return enif_make_badarg(env);
            }
            if (enif_get_double(env, head, &dval)) {
                data[i] = (float)dval;
            } else if (enif_get_long(env, head, &lval)) {
                data[i] = (float)lval;
            } else {
                free(data); return enif_make_badarg(env);
            }
        }
        status = nc_put_var_float(f->ncid, varid, data);
        free(data);
        break;
    }
    case NC_INT: {
        int *data = malloc(sizeof(int) * nvals);
        if (!data) return make_error(env, "out of memory");
        for (unsigned int i = 0; i < nvals; i++) {
            int ival;
            if (!enif_get_list_cell(env, tail, &head, &tail) ||
                !enif_get_int(env, head, &ival)) {
                free(data); return enif_make_badarg(env);
            }
            data[i] = ival;
        }
        status = nc_put_var_int(f->ncid, varid, data);
        free(data);
        break;
    }
    case NC_SHORT: {
        short *data = malloc(sizeof(short) * nvals);
        if (!data) return make_error(env, "out of memory");
        for (unsigned int i = 0; i < nvals; i++) {
            int ival;
            if (!enif_get_list_cell(env, tail, &head, &tail) ||
                !enif_get_int(env, head, &ival)) {
                free(data); return enif_make_badarg(env);
            }
            data[i] = (short)ival;
        }
        status = nc_put_var_short(f->ncid, varid, data);
        free(data);
        break;
    }
    case NC_BYTE: {
        signed char *data = malloc(sizeof(signed char) * nvals);
        if (!data) return make_error(env, "out of memory");
        for (unsigned int i = 0; i < nvals; i++) {
            int ival;
            if (!enif_get_list_cell(env, tail, &head, &tail) ||
                !enif_get_int(env, head, &ival)) {
                free(data); return enif_make_badarg(env);
            }
            data[i] = (signed char)ival;
        }
        status = nc_put_var_schar(f->ncid, varid, data);
        free(data);
        break;
    }
    case NC_INT64: {
        long long *data = malloc(sizeof(long long) * nvals);
        if (!data) return make_error(env, "out of memory");
        for (unsigned int i = 0; i < nvals; i++) {
            long lval;
            if (!enif_get_list_cell(env, tail, &head, &tail) ||
                !enif_get_long(env, head, &lval)) {
                free(data); return enif_make_badarg(env);
            }
            data[i] = (long long)lval;
        }
        status = nc_put_var_longlong(f->ncid, varid, data);
        free(data);
        break;
    }
    default:
        return make_error(env, "unsupported type for put_var");
    }

    if (status != NC_NOERR)
        return make_nc_error(env, status);
    return make_atom(env, "ok");
}

/* get_var(ref, varid) -> {:ok, {type, shape, [values]}} | {:error, reason}
 * Reads the entire variable into a flat list. */
static ERL_NIF_TERM nif_get_var(ErlNifEnv *env, int argc, const ERL_NIF_TERM argv[]) {
    NcFile *f;
    int varid;

    if (!get_nc_file(env, argv[0], &f))
        return enif_make_badarg(env);
    if (f->closed)
        return make_error(env, "file closed");
    if (!enif_get_int(env, argv[1], &varid))
        return enif_make_badarg(env);

    nc_type xtype;
    int status = nc_inq_vartype(f->ncid, varid, &xtype);
    if (status != NC_NOERR)
        return make_nc_error(env, status);

    int ndims;
    size_t *shape;
    status = get_var_shape(f->ncid, varid, &ndims, &shape);
    if (status != NC_NOERR)
        return make_nc_error(env, status);

    size_t total = 1;
    for (int i = 0; i < ndims; i++)
        total *= shape[i];

    /* Handle scalar variables */
    if (ndims == 0) total = 1;

    /* Build shape tuple */
    ERL_NIF_TERM shape_list = enif_make_list(env, 0);
    for (int i = ndims - 1; i >= 0; i--)
        shape_list = enif_make_list_cell(env, enif_make_long(env, (long)shape[i]), shape_list);
    free(shape);

    ERL_NIF_TERM data_list;

    switch (xtype) {
    case NC_DOUBLE: {
        double *data = malloc(sizeof(double) * total);
        if (!data) return make_error(env, "out of memory");
        status = nc_get_var_double(f->ncid, varid, data);
        if (status != NC_NOERR) { free(data); return make_nc_error(env, status); }
        data_list = enif_make_list(env, 0);
        for (size_t i = total; i > 0; i--)
            data_list = enif_make_list_cell(env, enif_make_double(env, data[i - 1]), data_list);
        free(data);
        break;
    }
    case NC_FLOAT: {
        float *data = malloc(sizeof(float) * total);
        if (!data) return make_error(env, "out of memory");
        status = nc_get_var_float(f->ncid, varid, data);
        if (status != NC_NOERR) { free(data); return make_nc_error(env, status); }
        data_list = enif_make_list(env, 0);
        for (size_t i = total; i > 0; i--)
            data_list = enif_make_list_cell(env, enif_make_double(env, (double)data[i - 1]), data_list);
        free(data);
        break;
    }
    case NC_INT: {
        int *data = malloc(sizeof(int) * total);
        if (!data) return make_error(env, "out of memory");
        status = nc_get_var_int(f->ncid, varid, data);
        if (status != NC_NOERR) { free(data); return make_nc_error(env, status); }
        data_list = enif_make_list(env, 0);
        for (size_t i = total; i > 0; i--)
            data_list = enif_make_list_cell(env, enif_make_int(env, data[i - 1]), data_list);
        free(data);
        break;
    }
    case NC_SHORT: {
        short *data = malloc(sizeof(short) * total);
        if (!data) return make_error(env, "out of memory");
        status = nc_get_var_short(f->ncid, varid, data);
        if (status != NC_NOERR) { free(data); return make_nc_error(env, status); }
        data_list = enif_make_list(env, 0);
        for (size_t i = total; i > 0; i--)
            data_list = enif_make_list_cell(env, enif_make_int(env, (int)data[i - 1]), data_list);
        free(data);
        break;
    }
    case NC_BYTE: case NC_UBYTE: {
        signed char *data = malloc(sizeof(signed char) * total);
        if (!data) return make_error(env, "out of memory");
        status = nc_get_var_schar(f->ncid, varid, data);
        if (status != NC_NOERR) { free(data); return make_nc_error(env, status); }
        data_list = enif_make_list(env, 0);
        for (size_t i = total; i > 0; i--)
            data_list = enif_make_list_cell(env, enif_make_int(env, (int)data[i - 1]), data_list);
        free(data);
        break;
    }
    case NC_INT64: {
        long long *data = malloc(sizeof(long long) * total);
        if (!data) return make_error(env, "out of memory");
        status = nc_get_var_longlong(f->ncid, varid, data);
        if (status != NC_NOERR) { free(data); return make_nc_error(env, status); }
        data_list = enif_make_list(env, 0);
        for (size_t i = total; i > 0; i--)
            data_list = enif_make_list_cell(env, enif_make_long(env, (long)data[i - 1]), data_list);
        free(data);
        break;
    }
    case NC_CHAR: {
        char *data = malloc(sizeof(char) * (total + 1));
        if (!data) return make_error(env, "out of memory");
        status = nc_get_var_text(f->ncid, varid, data);
        if (status != NC_NOERR) { free(data); return make_nc_error(env, status); }
        data[total] = '\0';
        data_list = enif_make_string(env, data, ERL_NIF_LATIN1);
        free(data);
        break;
    }
    default:
        return make_error(env, "unsupported type for get_var");
    }

    return make_ok(env, enif_make_tuple3(env,
        nc_type_to_atom(env, xtype),
        shape_list,
        data_list));
}

/* ---------- Attribute operations ---------- */

/* put_att(ref, varid, name, type, values) -> :ok | {:error, reason}
 * varid = -1 (NC_GLOBAL) for global attributes */
static ERL_NIF_TERM nif_put_att(ErlNifEnv *env, int argc, const ERL_NIF_TERM argv[]) {
    NcFile *f;
    int varid;
    char name[NC_MAX_NAME + 1];
    nc_type xtype;

    if (!get_nc_file(env, argv[0], &f))
        return enif_make_badarg(env);
    if (f->closed)
        return make_error(env, "file closed");
    if (!enif_get_int(env, argv[1], &varid))
        return enif_make_badarg(env);
    if (!enif_get_string(env, argv[2], name, sizeof(name), ERL_NIF_LATIN1))
        return enif_make_badarg(env);

    /* Check if value is a string (charlist) */
    char str_check[16];
    if (enif_get_atom(env, argv[3], str_check, sizeof(str_check), ERL_NIF_LATIN1) &&
        strcmp(str_check, "string") == 0) {
        /* argv[4] is a string value */
        unsigned int slen;
        if (!enif_get_list_length(env, argv[4], &slen))
            return enif_make_badarg(env);
        char *str = malloc(slen + 1);
        if (!str) return make_error(env, "out of memory");
        if (!enif_get_string(env, argv[4], str, slen + 1, ERL_NIF_LATIN1)) {
            free(str);
            return enif_make_badarg(env);
        }
        int status = nc_put_att_text(f->ncid, varid, name, slen, str);
        free(str);
        if (status != NC_NOERR)
            return make_nc_error(env, status);
        return make_atom(env, "ok");
    }

    if (!atom_to_nc_type(env, argv[3], &xtype))
        return enif_make_badarg(env);

    /* Numeric attribute - argv[4] is a list of values */
    unsigned int nvals;
    if (!enif_get_list_length(env, argv[4], &nvals))
        return enif_make_badarg(env);

    int status;
    ERL_NIF_TERM head, tail = argv[4];

    switch (xtype) {
    case NC_DOUBLE: {
        double *data = malloc(sizeof(double) * nvals);
        if (!data) return make_error(env, "out of memory");
        for (unsigned int i = 0; i < nvals; i++) {
            if (!enif_get_list_cell(env, tail, &head, &tail)) {
                free(data); return enif_make_badarg(env);
            }
            if (!enif_get_double(env, head, &data[i])) {
                long lval;
                if (enif_get_long(env, head, &lval))
                    data[i] = (double)lval;
                else { free(data); return enif_make_badarg(env); }
            }
        }
        status = nc_put_att_double(f->ncid, varid, name, xtype, nvals, data);
        free(data);
        break;
    }
    case NC_FLOAT: {
        float *data = malloc(sizeof(float) * nvals);
        if (!data) return make_error(env, "out of memory");
        for (unsigned int i = 0; i < nvals; i++) {
            double dval; long lval;
            if (!enif_get_list_cell(env, tail, &head, &tail)) {
                free(data); return enif_make_badarg(env);
            }
            if (enif_get_double(env, head, &dval)) data[i] = (float)dval;
            else if (enif_get_long(env, head, &lval)) data[i] = (float)lval;
            else { free(data); return enif_make_badarg(env); }
        }
        status = nc_put_att_float(f->ncid, varid, name, xtype, nvals, data);
        free(data);
        break;
    }
    case NC_INT: {
        int *data = malloc(sizeof(int) * nvals);
        if (!data) return make_error(env, "out of memory");
        for (unsigned int i = 0; i < nvals; i++) {
            if (!enif_get_list_cell(env, tail, &head, &tail) ||
                !enif_get_int(env, head, &data[i])) {
                free(data); return enif_make_badarg(env);
            }
        }
        status = nc_put_att_int(f->ncid, varid, name, xtype, nvals, data);
        free(data);
        break;
    }
    default:
        return make_error(env, "unsupported attribute type");
    }

    if (status != NC_NOERR)
        return make_nc_error(env, status);
    return make_atom(env, "ok");
}

/* get_att(ref, varid, name) -> {:ok, value} | {:error, reason} */
static ERL_NIF_TERM nif_get_att(ErlNifEnv *env, int argc, const ERL_NIF_TERM argv[]) {
    NcFile *f;
    int varid;
    char name[NC_MAX_NAME + 1];

    if (!get_nc_file(env, argv[0], &f))
        return enif_make_badarg(env);
    if (f->closed)
        return make_error(env, "file closed");
    if (!enif_get_int(env, argv[1], &varid))
        return enif_make_badarg(env);
    if (!enif_get_string(env, argv[2], name, sizeof(name), ERL_NIF_LATIN1))
        return enif_make_badarg(env);

    nc_type xtype;
    size_t len;
    int status = nc_inq_att(f->ncid, varid, name, &xtype, &len);
    if (status != NC_NOERR)
        return make_nc_error(env, status);

    ERL_NIF_TERM value;

    switch (xtype) {
    case NC_CHAR: {
        char *data = malloc(len + 1);
        if (!data) return make_error(env, "out of memory");
        status = nc_get_att_text(f->ncid, varid, name, data);
        if (status != NC_NOERR) { free(data); return make_nc_error(env, status); }
        data[len] = '\0';
        value = enif_make_string(env, data, ERL_NIF_LATIN1);
        free(data);
        break;
    }
    case NC_DOUBLE: {
        double *data = malloc(sizeof(double) * len);
        if (!data) return make_error(env, "out of memory");
        status = nc_get_att_double(f->ncid, varid, name, data);
        if (status != NC_NOERR) { free(data); return make_nc_error(env, status); }
        if (len == 1) {
            value = enif_make_double(env, data[0]);
        } else {
            value = enif_make_list(env, 0);
            for (size_t i = len; i > 0; i--)
                value = enif_make_list_cell(env, enif_make_double(env, data[i - 1]), value);
        }
        free(data);
        break;
    }
    case NC_FLOAT: {
        float *data = malloc(sizeof(float) * len);
        if (!data) return make_error(env, "out of memory");
        status = nc_get_att_float(f->ncid, varid, name, data);
        if (status != NC_NOERR) { free(data); return make_nc_error(env, status); }
        if (len == 1) {
            value = enif_make_double(env, (double)data[0]);
        } else {
            value = enif_make_list(env, 0);
            for (size_t i = len; i > 0; i--)
                value = enif_make_list_cell(env, enif_make_double(env, (double)data[i - 1]), value);
        }
        free(data);
        break;
    }
    case NC_INT: {
        int *data = malloc(sizeof(int) * len);
        if (!data) return make_error(env, "out of memory");
        status = nc_get_att_int(f->ncid, varid, name, data);
        if (status != NC_NOERR) { free(data); return make_nc_error(env, status); }
        if (len == 1) {
            value = enif_make_int(env, data[0]);
        } else {
            value = enif_make_list(env, 0);
            for (size_t i = len; i > 0; i--)
                value = enif_make_list_cell(env, enif_make_int(env, data[i - 1]), value);
        }
        free(data);
        break;
    }
    case NC_SHORT: {
        short *data = malloc(sizeof(short) * len);
        if (!data) return make_error(env, "out of memory");
        status = nc_get_att_short(f->ncid, varid, name, data);
        if (status != NC_NOERR) { free(data); return make_nc_error(env, status); }
        if (len == 1) {
            value = enif_make_int(env, (int)data[0]);
        } else {
            value = enif_make_list(env, 0);
            for (size_t i = len; i > 0; i--)
                value = enif_make_list_cell(env, enif_make_int(env, (int)data[i - 1]), value);
        }
        free(data);
        break;
    }
    default:
        return make_error(env, "unsupported attribute type");
    }

    return make_ok(env, value);
}

/* inq_attnames(ref, varid) -> {:ok, [name]} */
static ERL_NIF_TERM nif_inq_attnames(ErlNifEnv *env, int argc, const ERL_NIF_TERM argv[]) {
    NcFile *f;
    int varid;

    if (!get_nc_file(env, argv[0], &f))
        return enif_make_badarg(env);
    if (f->closed)
        return make_error(env, "file closed");
    if (!enif_get_int(env, argv[1], &varid))
        return enif_make_badarg(env);

    int natts;
    int status;
    if (varid == NC_GLOBAL) {
        status = nc_inq_natts(f->ncid, &natts);
    } else {
        status = nc_inq_varnatts(f->ncid, varid, &natts);
    }
    if (status != NC_NOERR)
        return make_nc_error(env, status);

    ERL_NIF_TERM list = enif_make_list(env, 0);
    for (int i = natts - 1; i >= 0; i--) {
        char name[NC_MAX_NAME + 1];
        status = nc_inq_attname(f->ncid, varid, i, name);
        if (status != NC_NOERR)
            return make_nc_error(env, status);
        list = enif_make_list_cell(env,
            enif_make_string(env, name, ERL_NIF_LATIN1), list);
    }
    return make_ok(env, list);
}

/* ---------- Define mode control ---------- */

/* enddef(ref) -> :ok | {:error, reason} */
static ERL_NIF_TERM nif_enddef(ErlNifEnv *env, int argc, const ERL_NIF_TERM argv[]) {
    NcFile *f;
    if (!get_nc_file(env, argv[0], &f))
        return enif_make_badarg(env);
    if (f->closed)
        return make_error(env, "file closed");

    int status = nc_enddef(f->ncid);
    if (status != NC_NOERR)
        return make_nc_error(env, status);
    return make_atom(env, "ok");
}

/* redef(ref) -> :ok | {:error, reason} */
static ERL_NIF_TERM nif_redef(ErlNifEnv *env, int argc, const ERL_NIF_TERM argv[]) {
    NcFile *f;
    if (!get_nc_file(env, argv[0], &f))
        return enif_make_badarg(env);
    if (f->closed)
        return make_error(env, "file closed");

    int status = nc_redef(f->ncid);
    if (status != NC_NOERR)
        return make_nc_error(env, status);
    return make_atom(env, "ok");
}

/* ---------- Slice read: get_vara ---------- */

/* get_vara(ref, varid, start, count) -> {:ok, {type, [values]}} */
static ERL_NIF_TERM nif_get_vara(ErlNifEnv *env, int argc, const ERL_NIF_TERM argv[]) {
    NcFile *f;
    int varid;

    if (!get_nc_file(env, argv[0], &f))
        return enif_make_badarg(env);
    if (f->closed)
        return make_error(env, "file closed");
    if (!enif_get_int(env, argv[1], &varid))
        return enif_make_badarg(env);

    unsigned int ndims_start, ndims_count;
    if (!enif_get_list_length(env, argv[2], &ndims_start) ||
        !enif_get_list_length(env, argv[3], &ndims_count) ||
        ndims_start != ndims_count)
        return enif_make_badarg(env);

    unsigned int ndims = ndims_start;
    size_t *start = malloc(sizeof(size_t) * ndims);
    size_t *count = malloc(sizeof(size_t) * ndims);
    if (!start || !count) { free(start); free(count); return make_error(env, "out of memory"); }

    ERL_NIF_TERM head, tail;
    tail = argv[2];
    for (unsigned int i = 0; i < ndims; i++) {
        long val;
        if (!enif_get_list_cell(env, tail, &head, &tail) ||
            !enif_get_long(env, head, &val)) {
            free(start); free(count); return enif_make_badarg(env);
        }
        start[i] = (size_t)val;
    }
    tail = argv[3];
    for (unsigned int i = 0; i < ndims; i++) {
        long val;
        if (!enif_get_list_cell(env, tail, &head, &tail) ||
            !enif_get_long(env, head, &val)) {
            free(start); free(count); return enif_make_badarg(env);
        }
        count[i] = (size_t)val;
    }

    size_t total = 1;
    for (unsigned int i = 0; i < ndims; i++)
        total *= count[i];

    nc_type xtype;
    int status = nc_inq_vartype(f->ncid, varid, &xtype);
    if (status != NC_NOERR) { free(start); free(count); return make_nc_error(env, status); }

    ERL_NIF_TERM data_list;

    switch (xtype) {
    case NC_DOUBLE: {
        double *data = malloc(sizeof(double) * total);
        if (!data) { free(start); free(count); return make_error(env, "out of memory"); }
        status = nc_get_vara_double(f->ncid, varid, start, count, data);
        free(start); free(count);
        if (status != NC_NOERR) { free(data); return make_nc_error(env, status); }
        data_list = enif_make_list(env, 0);
        for (size_t i = total; i > 0; i--)
            data_list = enif_make_list_cell(env, enif_make_double(env, data[i - 1]), data_list);
        free(data);
        break;
    }
    case NC_FLOAT: {
        float *data = malloc(sizeof(float) * total);
        if (!data) { free(start); free(count); return make_error(env, "out of memory"); }
        status = nc_get_vara_float(f->ncid, varid, start, count, data);
        free(start); free(count);
        if (status != NC_NOERR) { free(data); return make_nc_error(env, status); }
        data_list = enif_make_list(env, 0);
        for (size_t i = total; i > 0; i--)
            data_list = enif_make_list_cell(env, enif_make_double(env, (double)data[i - 1]), data_list);
        free(data);
        break;
    }
    case NC_INT: {
        int *data = malloc(sizeof(int) * total);
        if (!data) { free(start); free(count); return make_error(env, "out of memory"); }
        status = nc_get_vara_int(f->ncid, varid, start, count, data);
        free(start); free(count);
        if (status != NC_NOERR) { free(data); return make_nc_error(env, status); }
        data_list = enif_make_list(env, 0);
        for (size_t i = total; i > 0; i--)
            data_list = enif_make_list_cell(env, enif_make_int(env, data[i - 1]), data_list);
        free(data);
        break;
    }
    default: {
        free(start); free(count);
        return make_error(env, "unsupported type for get_vara");
    }
    }

    return make_ok(env, enif_make_tuple2(env, nc_type_to_atom(env, xtype), data_list));
}

/* ---------- NIF initialization ---------- */

static int load(ErlNifEnv *env, void **priv, ERL_NIF_TERM info) {
    NC_FILE_RES = enif_open_resource_type(env, NULL, "nc_file",
        nc_file_dtor, ERL_NIF_RT_CREATE, NULL);
    if (!NC_FILE_RES)
        return -1;
    return 0;
}

static ErlNifFunc nif_funcs[] = {
    /* File ops */
    {"nif_open",        2, nif_open,        ERL_NIF_DIRTY_JOB_IO_BOUND},
    {"nif_create",      2, nif_create,      ERL_NIF_DIRTY_JOB_IO_BOUND},
    {"nif_close",       1, nif_close,       ERL_NIF_DIRTY_JOB_IO_BOUND},
    {"nif_sync",        1, nif_sync,        ERL_NIF_DIRTY_JOB_IO_BOUND},
    {"nif_enddef",      1, nif_enddef,      0},
    {"nif_redef",       1, nif_redef,       0},
    /* Dimensions */
    {"nif_def_dim",     3, nif_def_dim,     0},
    {"nif_inq_dim",     2, nif_inq_dim,     0},
    {"nif_inq_dimids",  1, nif_inq_dimids,  0},
    /* Variables */
    {"nif_def_var",     4, nif_def_var,     0},
    {"nif_inq_var",     2, nif_inq_var,     0},
    {"nif_inq_varids",  1, nif_inq_varids,  0},
    {"nif_inq_varid",   2, nif_inq_varid,   0},
    /* Data */
    {"nif_put_var",     4, nif_put_var,     ERL_NIF_DIRTY_JOB_IO_BOUND},
    {"nif_get_var",     2, nif_get_var,     ERL_NIF_DIRTY_JOB_IO_BOUND},
    {"nif_get_vara",    4, nif_get_vara,    ERL_NIF_DIRTY_JOB_IO_BOUND},
    /* Attributes */
    {"nif_put_att",     5, nif_put_att,     0},
    {"nif_get_att",     3, nif_get_att,     0},
    {"nif_inq_attnames",2, nif_inq_attnames,0},
};

ERL_NIF_INIT(Elixir.Excdf.NIF, nif_funcs, load, NULL, NULL, NULL)
