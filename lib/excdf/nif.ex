defmodule Excdf.NIF do
  @moduledoc false
  @on_load :load_nif

  def load_nif do
    path = :filename.join(:code.priv_dir(:excdf), ~c"excdf_nif")
    :erlang.load_nif(path, 0)
  end

  # File operations
  def nif_open(_path, _mode), do: :erlang.nif_error(:not_loaded)
  def nif_create(_path, _mode), do: :erlang.nif_error(:not_loaded)
  def nif_close(_ref), do: :erlang.nif_error(:not_loaded)
  def nif_sync(_ref), do: :erlang.nif_error(:not_loaded)
  def nif_enddef(_ref), do: :erlang.nif_error(:not_loaded)
  def nif_redef(_ref), do: :erlang.nif_error(:not_loaded)

  # Dimension operations
  def nif_def_dim(_ref, _name, _len), do: :erlang.nif_error(:not_loaded)
  def nif_inq_dim(_ref, _dimid), do: :erlang.nif_error(:not_loaded)
  def nif_inq_dimids(_ref), do: :erlang.nif_error(:not_loaded)

  # Variable operations
  def nif_def_var(_ref, _name, _type, _dimids), do: :erlang.nif_error(:not_loaded)
  def nif_inq_var(_ref, _varid), do: :erlang.nif_error(:not_loaded)
  def nif_inq_varids(_ref), do: :erlang.nif_error(:not_loaded)
  def nif_inq_varid(_ref, _name), do: :erlang.nif_error(:not_loaded)

  # Data operations
  def nif_put_var(_ref, _varid, _type, _data), do: :erlang.nif_error(:not_loaded)
  def nif_get_var(_ref, _varid), do: :erlang.nif_error(:not_loaded)
  def nif_get_vara(_ref, _varid, _start, _count), do: :erlang.nif_error(:not_loaded)

  # Attribute operations
  def nif_put_att(_ref, _varid, _name, _type, _values), do: :erlang.nif_error(:not_loaded)
  def nif_get_att(_ref, _varid, _name), do: :erlang.nif_error(:not_loaded)
  def nif_inq_attnames(_ref, _varid), do: :erlang.nif_error(:not_loaded)
end
