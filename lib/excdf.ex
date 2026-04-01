defmodule Excdf do
  @moduledoc """
  Elixir bindings for the netCDF C library.

  Provides functions to create, read, and write netCDF files — the standard
  format for array-oriented scientific data (climate, ocean, atmospheric, etc.).

  ## Quick start

      # Create a new netCDF-4 file
      {:ok, nc} = Excdf.create("/tmp/example.nc", :netcdf4)

      # Define dimensions
      {:ok, x_dim} = Excdf.def_dim(nc, "x", 10)
      {:ok, y_dim} = Excdf.def_dim(nc, "y", 20)
      {:ok, time_dim} = Excdf.def_dim(nc, "time", :unlimited)

      # Define a variable
      {:ok, temp_var} = Excdf.def_var(nc, "temperature", :double, [time_dim, y_dim, x_dim])

      # Add attributes
      :ok = Excdf.put_att(nc, temp_var, "units", "kelvin")
      :ok = Excdf.put_att_global(nc, "title", "Example dataset")

      # Switch to data mode and write data
      :ok = Excdf.enddef(nc)
      :ok = Excdf.put_var(nc, temp_var, :double, List.duplicate(293.15, 10 * 20))

      # Close
      :ok = Excdf.close(nc)

  ## Reading

      {:ok, nc} = Excdf.open("/tmp/example.nc")
      {:ok, info} = Excdf.info(nc)
      {:ok, {_type, _shape, data}} = Excdf.get_var(nc, 0)
      :ok = Excdf.close(nc)
  """

  alias Excdf.NIF

  @nc_global -1

  # ── File operations ──────────────────────────────────────────────────

  @doc """
  Opens an existing netCDF file for reading.

  Pass `:write` as the second argument to open for read-write access.
  """
  @spec open(Path.t(), :read | :write) :: {:ok, reference()} | {:error, String.t()}
  def open(path, mode \\ :read) do
    NIF.nif_open(to_charlist(path), mode)
  end

  @doc """
  Creates a new netCDF file.

  Modes: `:classic`, `:classic64`, `:netcdf4`, `:netcdf4_classic`
  """
  @spec create(Path.t(), atom()) :: {:ok, reference()} | {:error, String.t()}
  def create(path, mode \\ :netcdf4) do
    NIF.nif_create(to_charlist(path), mode)
  end

  @doc "Closes an open netCDF file."
  @spec close(reference()) :: :ok | {:error, String.t()}
  def close(nc), do: NIF.nif_close(nc)

  @doc "Flushes buffered writes to disk."
  @spec sync(reference()) :: :ok | {:error, String.t()}
  def sync(nc), do: NIF.nif_sync(nc)

  @doc "Leaves define mode and enters data mode."
  @spec enddef(reference()) :: :ok | {:error, String.t()}
  def enddef(nc), do: NIF.nif_enddef(nc)

  @doc "Re-enters define mode from data mode."
  @spec redef(reference()) :: :ok | {:error, String.t()}
  def redef(nc), do: NIF.nif_redef(nc)

  # ── Dimensions ───────────────────────────────────────────────────────

  @doc """
  Defines a new dimension.

  Pass `:unlimited` for the length to create an unlimited (record) dimension.
  """
  @spec def_dim(reference(), String.t(), non_neg_integer() | :unlimited) ::
          {:ok, integer()} | {:error, String.t()}
  def def_dim(nc, name, length) do
    NIF.nif_def_dim(nc, to_charlist(name), length)
  end

  @doc "Returns `{name, length}` for the given dimension ID."
  @spec inq_dim(reference(), integer()) :: {:ok, {String.t(), non_neg_integer()}} | {:error, String.t()}
  def inq_dim(nc, dimid) do
    case NIF.nif_inq_dim(nc, dimid) do
      {:ok, {name, len}} -> {:ok, {to_string(name), len}}
      error -> error
    end
  end

  @doc "Returns a list of all dimension IDs in the file."
  @spec inq_dimids(reference()) :: {:ok, [integer()]} | {:error, String.t()}
  def inq_dimids(nc), do: NIF.nif_inq_dimids(nc)

  @doc """
  Returns a map of all dimensions: `%{"name" => length, ...}`.
  """
  @spec dimensions(reference()) :: {:ok, map()} | {:error, String.t()}
  def dimensions(nc) do
    with {:ok, dimids} <- inq_dimids(nc) do
      result =
        Enum.reduce_while(dimids, {:ok, %{}}, fn dimid, {:ok, acc} ->
          case inq_dim(nc, dimid) do
            {:ok, {name, len}} -> {:cont, {:ok, Map.put(acc, name, len)}}
            error -> {:halt, error}
          end
        end)

      result
    end
  end

  # ── Variables ────────────────────────────────────────────────────────

  @doc """
  Defines a new variable.

  Types: `:byte`, `:ubyte`, `:char`, `:short`, `:ushort`, `:int`, `:uint`,
  `:int64`, `:uint64`, `:float`, `:double`, `:string`
  """
  @spec def_var(reference(), String.t(), atom(), [integer()]) ::
          {:ok, integer()} | {:error, String.t()}
  def def_var(nc, name, type, dimids) do
    NIF.nif_def_var(nc, to_charlist(name), type, dimids)
  end

  @doc "Returns `{name, type, dimids}` for the given variable ID."
  @spec inq_var(reference(), integer()) ::
          {:ok, {String.t(), atom(), [integer()]}} | {:error, String.t()}
  def inq_var(nc, varid) do
    case NIF.nif_inq_var(nc, varid) do
      {:ok, {name, type, dimids}} -> {:ok, {to_string(name), type, dimids}}
      error -> error
    end
  end

  @doc "Returns the variable ID for the given variable name."
  @spec inq_varid(reference(), String.t()) :: {:ok, integer()} | {:error, String.t()}
  def inq_varid(nc, name) do
    NIF.nif_inq_varid(nc, to_charlist(name))
  end

  @doc "Returns a list of all variable IDs."
  @spec inq_varids(reference()) :: {:ok, [integer()]} | {:error, String.t()}
  def inq_varids(nc), do: NIF.nif_inq_varids(nc)

  # ── Data I/O ─────────────────────────────────────────────────────────

  @doc """
  Writes an entire variable's data from a flat list.

  The data must be provided in row-major (C) order.
  """
  @spec put_var(reference(), integer(), atom(), list()) :: :ok | {:error, String.t()}
  def put_var(nc, varid, type, data) when is_list(data) do
    NIF.nif_put_var(nc, varid, type, data)
  end

  @doc """
  Reads an entire variable, returning `{type, shape, data}`.

  Accepts a variable ID (integer) or variable name (string).
  Shape is a list of dimension lengths, data is a flat list in row-major order.
  """
  @spec get_var(reference(), integer() | String.t()) ::
          {:ok, {atom(), [integer()], list()}} | {:error, String.t()}
  def get_var(nc, name) when is_binary(name) do
    with {:ok, varid} <- inq_varid(nc, name) do
      get_var(nc, varid)
    end
  end

  def get_var(nc, varid) when is_integer(varid) do
    NIF.nif_get_var(nc, varid)
  end

  @doc """
  Reads a slice of a variable.

  `start` and `count` are lists of indices/lengths for each dimension.
  Returns `{type, data}`.
  """
  @spec get_vara(reference(), integer(), [non_neg_integer()], [pos_integer()]) ::
          {:ok, {atom(), list()}} | {:error, String.t()}
  def get_vara(nc, varid, start, count) do
    NIF.nif_get_vara(nc, varid, start, count)
  end

  # ── Attributes ───────────────────────────────────────────────────────

  @doc """
  Sets an attribute on a variable.

  For string attributes, pass a string value directly.
  For numeric attributes, pass a type atom and a list of values.

  ## Examples

      Excdf.put_att(nc, varid, "units", "kelvin")
      Excdf.put_att(nc, varid, "scale_factor", :double, [1.0])
  """
  @spec put_att(reference(), integer(), String.t(), String.t()) :: :ok | {:error, String.t()}
  def put_att(nc, varid, name, value) when is_binary(value) do
    NIF.nif_put_att(nc, varid, to_charlist(name), :string, to_charlist(value))
  end

  @spec put_att(reference(), integer(), String.t(), atom(), list()) :: :ok | {:error, String.t()}
  def put_att(nc, varid, name, type, values) when is_atom(type) and is_list(values) do
    NIF.nif_put_att(nc, varid, to_charlist(name), type, values)
  end

  @doc "Sets a global attribute (string value)."
  @spec put_att_global(reference(), String.t(), String.t()) :: :ok | {:error, String.t()}
  def put_att_global(nc, name, value) when is_binary(value) do
    put_att(nc, @nc_global, name, value)
  end

  @doc "Sets a global attribute (numeric value)."
  @spec put_att_global(reference(), String.t(), atom(), list()) :: :ok | {:error, String.t()}
  def put_att_global(nc, name, type, values) do
    put_att(nc, @nc_global, name, type, values)
  end

  @doc "Reads an attribute value."
  @spec get_att(reference(), integer(), String.t()) :: {:ok, term()} | {:error, String.t()}
  def get_att(nc, varid, name) do
    case NIF.nif_get_att(nc, varid, to_charlist(name)) do
      {:ok, value} when is_list(value) -> {:ok, to_string(value)}
      result -> result
    end
  end

  @doc "Reads a global attribute."
  @spec get_att_global(reference(), String.t()) :: {:ok, term()} | {:error, String.t()}
  def get_att_global(nc, name), do: get_att(nc, @nc_global, name)

  @doc "Lists attribute names for a variable (or global with varid = -1)."
  @spec inq_attnames(reference(), integer()) :: {:ok, [String.t()]} | {:error, String.t()}
  def inq_attnames(nc, varid) do
    case NIF.nif_inq_attnames(nc, varid) do
      {:ok, names} -> {:ok, Enum.map(names, &to_string/1)}
      error -> error
    end
  end

  @doc "Lists global attribute names."
  @spec inq_attnames_global(reference()) :: {:ok, [String.t()]} | {:error, String.t()}
  def inq_attnames_global(nc), do: inq_attnames(nc, @nc_global)

  # ── Introspection ────────────────────────────────────────────────────

  @doc """
  Returns a summary of the file contents: dimensions, variables, and global attributes.

      {:ok, %{dimensions: %{...}, variables: [%{...}, ...], global_attributes: %{...}}}
  """
  @spec info(reference()) :: {:ok, map()} | {:error, String.t()}
  def info(nc) do
    with {:ok, dims} <- dimensions(nc),
         {:ok, varids} <- inq_varids(nc),
         {:ok, vars} <- collect_var_info(nc, varids),
         {:ok, gatt_names} <- inq_attnames_global(nc),
         {:ok, gatts} <- collect_atts(nc, @nc_global, gatt_names) do
      {:ok,
       %{
         dimensions: dims,
         variables: vars,
         global_attributes: gatts
       }}
    end
  end

  defp collect_var_info(nc, varids) do
    result =
      Enum.reduce_while(varids, {:ok, []}, fn varid, {:ok, acc} ->
        with {:ok, {name, type, dimids}} <- inq_var(nc, varid),
             {:ok, att_names} <- inq_attnames(nc, varid),
             {:ok, atts} <- collect_atts(nc, varid, att_names) do
          var_info = %{
            id: varid,
            name: name,
            type: type,
            dimids: dimids,
            attributes: atts
          }

          {:cont, {:ok, acc ++ [var_info]}}
        else
          error -> {:halt, error}
        end
      end)

    result
  end

  defp collect_atts(nc, varid, names) do
    Enum.reduce_while(names, {:ok, %{}}, fn name, {:ok, acc} ->
      case get_att(nc, varid, name) do
        {:ok, val} -> {:cont, {:ok, Map.put(acc, name, val)}}
        error -> {:halt, error}
      end
    end)
  end
end
