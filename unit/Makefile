# -*- Mode: makefile-gmake -*-

.PHONY: clean all

# SKIP_UNITS leaves some out, e.g. for a checker they can't run under
UNITS = unit_util unit_iface unit_ims unit_ims_call unit_ims_sms unit_cm_dbus unit_nm_dbus
RUN_UNITS = $(filter-out $(SKIP_UNITS),$(UNITS))

all:
%:
	@for u in $(RUN_UNITS); do $(MAKE) -C $$u $* || exit 1; done

clean:
	@for u in $(UNITS); do $(MAKE) -C $$u clean; done
