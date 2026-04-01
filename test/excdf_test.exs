defmodule ExcdfTest do
  use ExUnit.Case

  @test_dir System.tmp_dir!()

  defp test_path(name), do: Path.join(@test_dir, "excdf_test_#{name}.nc")

  setup do
    on_exit(fn ->
      Path.wildcard(Path.join(@test_dir, "excdf_test_*.nc"))
      |> Enum.each(&File.rm/1)
    end)

    :ok
  end

  describe "file operations" do
    test "create and close a netcdf4 file" do
      path = test_path("create")
      assert {:ok, nc} = Excdf.create(path, :netcdf4)
      assert :ok = Excdf.close(nc)
      assert File.exists?(path)
    end

    test "create classic format" do
      path = test_path("classic")
      assert {:ok, nc} = Excdf.create(path, :classic)
      assert :ok = Excdf.close(nc)
    end

    test "open for reading" do
      path = test_path("open_read")
      {:ok, nc} = Excdf.create(path, :netcdf4)
      :ok = Excdf.close(nc)

      assert {:ok, nc2} = Excdf.open(path)
      assert :ok = Excdf.close(nc2)
    end

    test "open nonexistent file returns error" do
      assert {:error, _reason} = Excdf.open("/tmp/excdf_nonexistent_abc123.nc")
    end
  end

  describe "dimensions" do
    test "define and inquire dimensions" do
      path = test_path("dims")
      {:ok, nc} = Excdf.create(path, :netcdf4)

      assert {:ok, 0} = Excdf.def_dim(nc, "x", 10)
      assert {:ok, 1} = Excdf.def_dim(nc, "y", 20)
      assert {:ok, 2} = Excdf.def_dim(nc, "time", :unlimited)

      assert {:ok, {"x", 10}} = Excdf.inq_dim(nc, 0)
      assert {:ok, {"y", 20}} = Excdf.inq_dim(nc, 1)
      assert {:ok, {"time", 0}} = Excdf.inq_dim(nc, 2)

      assert {:ok, [0, 1, 2]} = Excdf.inq_dimids(nc)

      assert {:ok, %{"x" => 10, "y" => 20, "time" => 0}} = Excdf.dimensions(nc)

      :ok = Excdf.close(nc)
    end
  end

  describe "variables" do
    test "define and inquire variables" do
      path = test_path("vars")
      {:ok, nc} = Excdf.create(path, :netcdf4)
      {:ok, x_dim} = Excdf.def_dim(nc, "x", 5)
      {:ok, y_dim} = Excdf.def_dim(nc, "y", 3)

      assert {:ok, 0} = Excdf.def_var(nc, "temp", :double, [x_dim, y_dim])
      assert {:ok, 1} = Excdf.def_var(nc, "pressure", :float, [x_dim])

      assert {:ok, {"temp", :double, [0, 1]}} = Excdf.inq_var(nc, 0)
      assert {:ok, {"pressure", :float, [0]}} = Excdf.inq_var(nc, 1)

      assert {:ok, [0, 1]} = Excdf.inq_varids(nc)
      assert {:ok, 0} = Excdf.inq_varid(nc, "temp")

      :ok = Excdf.close(nc)
    end
  end

  describe "data I/O" do
    test "write and read double data" do
      path = test_path("data_double")
      {:ok, nc} = Excdf.create(path, :netcdf4)
      {:ok, x_dim} = Excdf.def_dim(nc, "x", 4)
      {:ok, varid} = Excdf.def_var(nc, "vals", :double, [x_dim])
      :ok = Excdf.enddef(nc)

      data = [1.0, 2.0, 3.0, 4.0]
      assert :ok = Excdf.put_var(nc, varid, :double, data)
      :ok = Excdf.close(nc)

      # Read it back
      {:ok, nc2} = Excdf.open(path)
      assert {:ok, {:double, [4], ^data}} = Excdf.get_var(nc2, 0)
      :ok = Excdf.close(nc2)
    end

    test "write and read integer data" do
      path = test_path("data_int")
      {:ok, nc} = Excdf.create(path, :netcdf4)
      {:ok, x_dim} = Excdf.def_dim(nc, "x", 3)
      {:ok, varid} = Excdf.def_var(nc, "counts", :int, [x_dim])
      :ok = Excdf.enddef(nc)

      data = [10, 20, 30]
      assert :ok = Excdf.put_var(nc, varid, :int, data)
      :ok = Excdf.close(nc)

      {:ok, nc2} = Excdf.open(path)
      assert {:ok, {:int, [3], ^data}} = Excdf.get_var(nc2, 0)
      :ok = Excdf.close(nc2)
    end

    test "write and read float data" do
      path = test_path("data_float")
      {:ok, nc} = Excdf.create(path, :netcdf4)
      {:ok, x_dim} = Excdf.def_dim(nc, "x", 2)
      {:ok, varid} = Excdf.def_var(nc, "vals", :float, [x_dim])
      :ok = Excdf.enddef(nc)

      assert :ok = Excdf.put_var(nc, varid, :float, [1.5, 2.5])
      :ok = Excdf.close(nc)

      {:ok, nc2} = Excdf.open(path)
      assert {:ok, {:float, [2], read_data}} = Excdf.get_var(nc2, 0)
      assert length(read_data) == 2
      assert_in_delta Enum.at(read_data, 0), 1.5, 0.001
      assert_in_delta Enum.at(read_data, 1), 2.5, 0.001
      :ok = Excdf.close(nc2)
    end

    test "write and read multidimensional data" do
      path = test_path("data_2d")
      {:ok, nc} = Excdf.create(path, :netcdf4)
      {:ok, x_dim} = Excdf.def_dim(nc, "x", 3)
      {:ok, y_dim} = Excdf.def_dim(nc, "y", 2)
      {:ok, varid} = Excdf.def_var(nc, "grid", :double, [x_dim, y_dim])
      :ok = Excdf.enddef(nc)

      # 3x2 grid in row-major order
      data = [1.0, 2.0, 3.0, 4.0, 5.0, 6.0]
      assert :ok = Excdf.put_var(nc, varid, :double, data)
      :ok = Excdf.close(nc)

      {:ok, nc2} = Excdf.open(path)
      assert {:ok, {:double, [3, 2], ^data}} = Excdf.get_var(nc2, 0)
      :ok = Excdf.close(nc2)
    end

    test "get_var by name" do
      path = test_path("data_by_name")
      {:ok, nc} = Excdf.create(path, :netcdf4)
      {:ok, x_dim} = Excdf.def_dim(nc, "x", 2)
      {:ok, _varid} = Excdf.def_var(nc, "myvar", :int, [x_dim])
      :ok = Excdf.enddef(nc)
      :ok = Excdf.put_var(nc, 0, :int, [42, 99])
      :ok = Excdf.close(nc)

      {:ok, nc2} = Excdf.open(path)
      assert {:ok, {:int, [2], [42, 99]}} = Excdf.get_var(nc2, "myvar")
      :ok = Excdf.close(nc2)
    end

    test "get_vara reads a slice" do
      path = test_path("data_slice")
      {:ok, nc} = Excdf.create(path, :netcdf4)
      {:ok, x_dim} = Excdf.def_dim(nc, "x", 5)
      {:ok, varid} = Excdf.def_var(nc, "vals", :double, [x_dim])
      :ok = Excdf.enddef(nc)
      :ok = Excdf.put_var(nc, varid, :double, [10.0, 20.0, 30.0, 40.0, 50.0])
      :ok = Excdf.close(nc)

      {:ok, nc2} = Excdf.open(path)
      assert {:ok, {:double, [20.0, 30.0, 40.0]}} = Excdf.get_vara(nc2, 0, [1], [3])
      :ok = Excdf.close(nc2)
    end
  end

  describe "attributes" do
    test "string attributes on variables" do
      path = test_path("attrs_str")
      {:ok, nc} = Excdf.create(path, :netcdf4)
      {:ok, x_dim} = Excdf.def_dim(nc, "x", 5)
      {:ok, varid} = Excdf.def_var(nc, "temp", :double, [x_dim])

      assert :ok = Excdf.put_att(nc, varid, "units", "kelvin")
      assert :ok = Excdf.put_att(nc, varid, "long_name", "Temperature")
      :ok = Excdf.close(nc)

      {:ok, nc2} = Excdf.open(path)
      {:ok, vid} = Excdf.inq_varid(nc2, "temp")
      assert {:ok, "kelvin"} = Excdf.get_att(nc2, vid, "units")
      assert {:ok, "Temperature"} = Excdf.get_att(nc2, vid, "long_name")
      :ok = Excdf.close(nc2)
    end

    test "numeric attributes" do
      path = test_path("attrs_num")
      {:ok, nc} = Excdf.create(path, :netcdf4)
      {:ok, x_dim} = Excdf.def_dim(nc, "x", 5)
      {:ok, varid} = Excdf.def_var(nc, "temp", :double, [x_dim])

      assert :ok = Excdf.put_att(nc, varid, "scale", :double, [1.0])
      assert :ok = Excdf.put_att(nc, varid, "offset", :int, [0])
      :ok = Excdf.close(nc)

      {:ok, nc2} = Excdf.open(path)
      {:ok, vid} = Excdf.inq_varid(nc2, "temp")
      assert {:ok, 1.0} = Excdf.get_att(nc2, vid, "scale")
      assert {:ok, 0} = Excdf.get_att(nc2, vid, "offset")
      :ok = Excdf.close(nc2)
    end

    test "global attributes" do
      path = test_path("global_attrs")
      {:ok, nc} = Excdf.create(path, :netcdf4)

      assert :ok = Excdf.put_att_global(nc, "title", "Test dataset")
      assert :ok = Excdf.put_att_global(nc, "version", :int, [1])
      :ok = Excdf.close(nc)

      {:ok, nc2} = Excdf.open(path)
      assert {:ok, "Test dataset"} = Excdf.get_att_global(nc2, "title")
      assert {:ok, 1} = Excdf.get_att_global(nc2, "version")

      assert {:ok, names} = Excdf.inq_attnames_global(nc2)
      assert "title" in names
      assert "version" in names
      :ok = Excdf.close(nc2)
    end
  end

  describe "info/1" do
    test "returns full file summary" do
      path = test_path("info")
      {:ok, nc} = Excdf.create(path, :netcdf4)
      {:ok, x_dim} = Excdf.def_dim(nc, "x", 10)
      {:ok, _varid} = Excdf.def_var(nc, "data", :double, [x_dim])
      :ok = Excdf.put_att(nc, 0, "units", "meters")
      :ok = Excdf.put_att_global(nc, "title", "Info test")
      :ok = Excdf.close(nc)

      {:ok, nc2} = Excdf.open(path)
      assert {:ok, info} = Excdf.info(nc2)

      assert info.dimensions == %{"x" => 10}
      assert length(info.variables) == 1

      [var] = info.variables
      assert var.name == "data"
      assert var.type == :double
      assert var.attributes["units"] == "meters"

      assert info.global_attributes["title"] == "Info test"
      :ok = Excdf.close(nc2)
    end
  end
end
