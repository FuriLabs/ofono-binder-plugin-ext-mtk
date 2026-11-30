# -*- Mode: makefile-gmake -*-

.PHONY: clean all

all:
%:
	@$(MAKE) -C unit_util $*
	@$(MAKE) -C unit_ims $*
	@$(MAKE) -C unit_ims_call $*
	@$(MAKE) -C unit_ims_sms $*

clean:
	@$(MAKE) -C unit_util clean
	@$(MAKE) -C unit_ims clean
	@$(MAKE) -C unit_ims_call clean
	@$(MAKE) -C unit_ims_sms clean
