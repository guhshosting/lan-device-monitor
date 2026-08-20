Name: lan-device-monitor
Version: 1.0.0
Release: 1%{?dist}
Summary: Passive Linux LAN neighbour monitor
License: MIT
BuildRequires: cmake gcc-c++ make

%description
Read-only command-line utility that records local neighbour-table devices.

%prep
%autosetup -n %{name}-%{version}

%build
%cmake
%cmake_build

%install
%cmake_install

%files
%license LICENSE
%doc README.md CHANGELOG.md docs/ARCHITECTURE.md
/usr/bin/lan-device-monitor
/usr/share/man/man1/lan-device-monitor.1*
