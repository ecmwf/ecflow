# SPDX-FileCopyrightText: 2009- European Centre for Medium-Range Weather Forecasts (ECMWF)
# SPDX-License-Identifier: Apache-2.0

# The privileged test image of the ecFlow Personas (see README.md): the accounts and tools used by the s_persona tests,
# which run as root, and run code and servers under the server account.

ARG BASE_IMAGE=marcosbento/lumen:ubuntu-26.04
FROM ${BASE_IMAGE}

USER root

# setpriv (util-linux) runs code with ambient capabilities; setcap and getcap (libcap2-bin) give file capabilities;
# setfacl (acl) gives an executable an extended access control list
RUN apt-get update \
 && apt-get install -y --no-install-recommends util-linux libcap2-bin acl \
 && rm -rf /var/lib/apt/lists/*

# The server account, and the two test accounts named by the Personas of the tests; alice also belongs to the group
# personas, and to the group users (gid 100), below her own group, so that the supplementary groups of an account are
# checked, in any order of their ids
RUN useradd --create-home --user-group ecflow \
 && for account in alice bob; do \
      useradd --create-home --user-group --shell /bin/bash "${account}"; \
    done \
 && groupadd personas \
 && usermod --append --groups personas,users alice

# The default Persona of the tests, an account without login and with a group of its own; and an account in the group
# of the server account, which the server refuses as its default Persona
RUN useradd --system --user-group --shell /usr/sbin/nologin --home-dir /nonexistent --no-create-home ecflow-default \
 && useradd --create-home --user-group --shell /bin/bash --groups ecflow ecflow-sharing

# The markers of the image: the tests run, and are never skipped, when either is present
RUN touch /etc/ecflow-persona-test-image
ENV ECF_TEST_PERSONA_IMAGE=1
