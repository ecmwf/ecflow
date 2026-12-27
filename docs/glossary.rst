.. SPDX-FileCopyrightText: 2009- European Centre for Medium-Range Weather Forecasts (ECMWF)
.. SPDX-License-Identifier: Apache-2.0

.. index::
   single: Glossary

.. _glossary:

Glossary
********

.. glossary::
   :sorted:

   aborted
      Is a :term:`node` :term:`status`.

      When the :term:`ECF_JOB_CMD` fails or the :term:`job file` sends a :term:`ecflow_client` --abort :term:`task command`, then
      the task is placed into a aborted state.

   active
      Is a :term:`node` :term:`status`.

      If :term:`job creation` was successful, and :term:`job file` has started, then the :term:`ecflow_client` --init
      :term:`task command` is received by the :term:`ecflow_server` and the :term:`task` is placed into a active state

   autocancel
      autocancel is a way to automatically delete a :term:`node` which has completed.

      The delete may be delayed by an amount of time in hours and minutes or
      expressed in days. Any node may have a single autocancel attribute.
      If the auto cancelled node is referenced in the :term:`trigger` expression of other nodes
      it may leave the node waiting. This can be solved by making sure the :term:`trigger`
      expression also checks for the :term:`unknown` state. i.e.:

      .. code-block:: shell

         trigger node_to_cancel == complete or node_to_cancel == unknown

      This guards against the 'node_to_cancel' being undefined or deleted

      See also:

      .. list-table::

         * - :ref:`python_api`
           - :py:class:`ecflow.Autocancel`, :py:class:`ecflow.Node.add_autocancel`
         * - :ref:`grammar`
           - :ref:`autocancel <attr-autocancel>`

   autoarchive
      autoarchive is a way to automatically archive a :term:`node` which has completed: its children are
      written to a file and removed from the server, to reduce the size of the definitions it holds.

      The time of the archiving is either:

      - a delay after completion, in hours and minutes (``+hh:mm``) or in days;
      - a time of day after completion (``hh:mm``).

      With ``-i``, a node left queued or aborted is archived as well. The archived children are restored by
      :term:`autorestore`, or by the ``--restore`` command.

      .. code-block:: shell

         autoarchive +01:00   # archive one hour after completion
         autoarchive 2        # archive two days after completion
         autoarchive 1 -i     # archive one day after completion, or after being left queued or aborted

      See also:

      .. list-table::

         * - :ref:`python_api`
           - :py:class:`ecflow.Autoarchive`, :py:class:`ecflow.Node.add_autoarchive`
         * - :ref:`grammar`
           - :ref:`attr-autoarchive`

   autorestore
      autorestore is a way to automatically restore archived nodes (see :term:`autoarchive`). The restoration
      happens when the node holding the attribute completes, and again whenever one of its descendants
      completes while it is complete.

      .. code-block:: shell

         autorestore /suite/archived_family ./farchive_now

      See also:

      .. list-table::

         * - :ref:`python_api`
           - :py:class:`ecflow.Autorestore`, :py:class:`ecflow.Node.add_autorestore`
         * - :ref:`grammar`
           - :ref:`attr-autorestore`

   aviso
      An aviso is an attribute of a :term:`Task<task>` (or an alias of a task), and creates a
      dependency on notifications published by an Aviso server.

      A :term:`Task<task>` with an aviso attribute is held from executing until a
      notification matching the configured listener is received; each notification
      releases the task once, following a behaviour similar to a :term:`trigger` or a
      time dependency (e.g. :term:`cron`).

      The options, the listener, the credentials file, the release of the node, the generated
      variables, the reported errors and the version requirements are described in
      :ref:`text_based_def_aviso`.

      `Only one aviso attribute is allowed per task`, none on a :term:`suite` or a
      :term:`family`, and none on a node with a :term:`mirror` attribute. The notification that released the task is made available to the job as
      generated variables.

   check point
      The check point file is like the :term:`suite definition`, but includes all the state information.

      It is periodically saved by the :term:`ecflow_server`.

      It can be used to recover the state of the node tree should server die, or machine crash.

      By default when a :term:`ecflow_server` is started it will look to load the check point file.

      The default check point file name is <host>.<port>.ecf.check. This can be overridden by the ECF_CHECK environment variable

      The check point file format is the same as the defs file format (from release 4.7.0 onwards). However, the indentation has been removed to preserve space. To view with indentation use:

      .. code-block:: shell

         ecflow_client --load=<check_point_file> print check_only

   child command
      See :term:`task command`.

   clock
      A clock is an attribute of a :term:`suite`.

      A gain can be specified to offset from the given date.

      The hybrid and real clocks always runs in phase with the system clock (UTC in UNIX)
      but can have any offset from the system clock.

      The clock can be :

         * :term:`hybrid clock`

         * :term:`real clock`

         * :term:`virtual clock`

      :term:`time`, :term:`day` and :term:`date` and :term:`cron` :term:`dependencies`
      work a little differently under the clocks.

      The default clock type is hybrid.

      If the :term:`ecflow_server` is :term:`shutdown` or :term:`halted` the job :term:`scheduling` is suspended.
      If this suspension is left for period of time, then it can affect task submission under **hybrid** and **real** clocks.
      In particular it will affect :term:`task`\ s with :term:`time`, :term:`today` or :term:`cron` :term:`dependencies`.

         - :term:`dependencies` with time series, can result in missed time slots:

           .. code-block:: shell

               time 10:00 20:00 00:15    # If server is suspended > 15 minutes, time slots can be missed
               time +00:05 20:00 00:15   # start 5 minutes after the start of the suite, then every 15m until 20:00

         - When the server is placed back into :term:`running` state any time :term:`dependencies`
           with an expired time slot are submitted straight away. i.e if :term:`ecflow_server` is
           :term:`halted` at 10:59 and then placed back into :term:`running` state at 11:20:

           .. code-block:: shell

               time 11:00

           Then any :term:`task` with a expired single time slot dependency will be submitted straight away.

      See also:

      .. list-table::
         :widths: 40 60

         * - :ref:`python_api`
           - :py:class:`ecflow.Clock`, :py:class:`ecflow.Suite.add_clock`
         * - :ref:`grammar`
           - :ref:`clock <attr-clock>`

   complete
      Is a :term:`node` :term:`status`.

      The node can be set to complete:

      - By the :term:`complete expression`
      - At job end when the :term:`task` receives the :ref:`ecflow_client –complete <complete_cli>` :term:`task command`
      - Manually via the command line or GUI. When this happens any time attributes are expired in order.


   complete expression
      Force a node to be complete **if** the expression evaluates, without running any of the nodes.

      This allows the user to have tasks in the suite which run only in case others fail.
      In practice the node would need to have a :term:`trigger` also.

      .. list-table::
         :widths: 40 60

         * - :ref:`ecflow_cli`
           - :ref:`--complete <complete_cli>`
         * - :ref:`python_api`
           - :py:class:`ecflow.Expression`, :py:class:`ecflow.Node.add_complete`
         * - :ref:`rust_api`
           - :ref:`Client::child_complete <rust_client_child_complete>`
         * - :ref:`grammar`
           - :ref:`complete <attr-complete>`

   cron
      A :term:`cron` defines a time dependency for a :term:`node`, similar to :term:`time`,
      but defined in terms of a time series at which the node is allowed to execute.

      The time series can be either absolute (:code:`hh:mm`, based on plain wall-clock)
      or relative (:code:`+hh:mm`, considering the suite begin or the last :term:`repeat`
      increment as reference).

      An absolute cron resets itself automatically every day at midnight, while a relative cron
      does not (i.e. once its elapsed window runs out it stays inactive forever, unless it
      is associated with a :term:`repeat` attribute that resets it).
      See :ref:`text_based_def_cron` for the detailed timing tables.

      See also:

      .. list-table::
         :widths: 40 60

         * - Text Definition
           - :ref:`cron<text_based_def_cron>`
         * - :ref:`python_api`
           - :py:class:`ecflow.Cron`, :py:class:`ecflow.Node.add_cron`
         * - :ref:`grammar`
           - :ref:`cron <attr-cron>`

   date
      This defines a date dependency for a node.

      There can be multiple date dependencies.
      The European format is used for dates, which is: dd.mm.yy as in 31.12.2007.
      Any of the three number fields can be expressed with a wildcard `*` to mean any valid value.
      Thus, 01.*.* means the first day of every month of every year.

      If a :term:`hybrid clock` is defined, any node held by a date dependency will be set to :term:`complete` at the beginning
      of the :term:`suite`, without running the corresponding job. Otherwise under a hybrid clock the :term:`suite` would
      never :term:`complete`.

      .. list-table::
         :widths: 40 60

         * - :ref:`python_api`
           - :py:class:`ecflow.Date`, :py:class:`ecflow.Node.add_date`
         * - :ref:`grammar`
           - :ref:`date <attr-date>`

   day
      This defines a day dependency for a  node.

      There can be multiple day dependencies.

      If a :term:`hybrid clock` is defined, any node held by a day dependency will be set to :term:`complete` at the beginning
      of the :term:`suite`, without running the corresponding job. Otherwise under a hybrid clock the :term:`suite` would
      never :term:`complete`.

      .. list-table::

         * - :ref:`python_api`
           - :py:class:`ecflow.Day`, :py:class:`ecflow.Node.add_day`
         * - :ref:`grammar`
           - :ref:`day <attr-day>`

   defstatus
      A defstatus is a :term:`node` attribute, that determines the default state assigned to the node
      when it *begins* or is *requeued*.

      Unless explicitly defined by the user, the default state of a node is :term:`queued`.

      The values for defstatus are:

      - :term:`unknown`
      - :term:`complete`
      - :term:`queued`
      - :term:`aborted`
      - :term:`submitted`
      - :term:`active`
      - :term:`suspended`

      The defstatus value 'suspended' is particular, in the sense that, at begin/re-queue time, it sets the
      node to state 'queued' but requires an explicit resume instruction by the user to eventually allow the
      node to move to the 'submitted' state (the node is effectively *suspended* in the meantime).

      .. important::

         Although valid, the use of the values 'unknown', 'submitted' and 'active' is not recommended!

         For a :term:`task`, these values very likely mean the node adopts an inconsistent state (e.g. a task
         with 'active' state, but never actually submitted).

         For a :term:`suite` or a :term:`family`, the only meaningful values are 'queued', 'complete' and
         'suspended'. The remaining values have no lasting effect: the state is assigned to the node alone,
         is not propagated to the children, and is superseded as soon as any of the children changes state.


      defstatus is useful in preventing suites from running automatically once begun or in setting
      tasks complete so they can be run selectively.

      See also:

      .. list-table::

         * - :ref:`python_api`
           - :py:class:`ecflow.DState`, :py:class:`ecflow.Node.add_defstatus`
         * - :ref:`grammar`
           - :ref:`defstatus <attr-defstatus>`

   dependencies
      Dependencies are attributes of node, that can suppress/hold a :term:`task` from taking part in :term:`job creation`.

      They include :term:`trigger`, :term:`date`, :term:`day`, :term:`time`, :term:`today`, :term:`cron`, :term:`complete expression`, :term:`inlimit` and  :term:`limit`.

      A :term:`task` that is dependent cannot be started as long as some dependency is holding it or any of its **parent** :term:`node` s.

      The :term:`ecflow_server` will check the dependencies every minute, during normal :term:`scheduling` **and** when any
      :term:`task command` causes a state change in the :term:`suite definition`.

   directives
      Directives appear in a ecf script. (i.e. typically .ecf file, but could be .py file).Directives start with a % character. This is referred to as :term:`ECF_MICRO` character.

      The directives are used in two main context.

         - Preprocessing directives. In this case the directive starts as the **first** character on a line in a :term:`ecf script` file.
           See the table below which shows the allowable values. Only one directive is allowed on the line.

         - Variable directives. We use two :term:`ECF_MICRO` characters ie %VAR%, in this case they can occur **anywhere** on
           the line and in any number.

           .. code-block:: shell

               %CAR% %TYPE% %WISHLIST%

           These directives take part in :term:`variable substitution`.

           If the micro characters are not paired (i.e uneven) then :term:`variable substitution` cannot take place
           hence an error message is issued.

           .. code-block:: shell

               port=%ECF_PORT       # error issued since '%' micro character are not paired.

           However an uneven number of micro character are allowed, **If** the line begins with '#' comment character.

           .. code-block:: shell

               # This is a comment line with a single micro character % no error issued
               # port=%ECF_PORT        again no error issued

      Directives are expanded during :term:`pre-processing`. Examples include:

      ====================== ============================================================================
      Symbol                                  Meaning
      ====================== ============================================================================
      %include <filename>    %ECF_INCLUDE% directory is searched for the :file:`filename` and the contents
                             included into the job file. If that variable is not defined :term:`ECF_HOME` is used.
                             If the :term:`ECF_INCLUDE` is defined but the file does not exist, then we look in
                             :term:`ECF_HOME`. This allows specific files to be placed in ECF_INCLUDE and the
                             more general/common include files to be placed in ECF_HOME.
                             This is the recommended format
      %include "filename"    Include the contents of the file:
                             %ECF_HOME%/%SUITE%/%FAMILY%/filename into the job.
      %include filename      Include the contents of the file :file:`filename` into the output. The only form
                             that can be used safely must start with a slash '/'
      %includenopp filename  Same as %include, but the file is not interpreted at all.
      %comment               Starts a comment, which is ended by %end directive.
                             The section enclosed by %comment - %end is removed during :term:`pre-processing`
      %manual                Starts a manual, which is ended by %end directive.
                             The section enclosed by %manual - %end is removed during :term:`pre-processing`.
                             The manual directive is used to create the :term:`manual page`
                             show in :term:`ecflow_ui`.
      %nopp                  Stop pre-processing until a line starting with %end is found.
                             No interpretation of the text will be done (i.e. no variable substitutions)
      %end                   End processing of %comment or %manual or %nopp
      %ecfmicro CHAR         Change the directive character, to the character given. If set in an
                             include file the effect is retained for the rest of the job (or until
                             set again). It should be noted that the ecfmicro directive specified in
                             the :term:`ecf script` file, does **not** effect the variable substitution
                             for :term:`ECF_JOB_CMD`, :term:`ECF_KILL_CMD` or :term:`ECF_STATUS_CMD` variables. They still use
                             :term:`ECF_MICRO`. If no ecfmicro directive exists, we default to using
                             :term:`ECF_MICRO` from the :term:`suite definition`
      ====================== ============================================================================

      From ecFlow release 4.4.0, use of %VAR% (variable substitution) can be a part of the include filename. i.e.:

      .. code-block:: shell

         # %file% must be defined, on the task, or on the parent hierarchy
         %include <%file%.h>

         # use %INCLUDEFILE% if defined (on the task, or on the parent hierarchy,
         # and MUST follow one of formats above: ".filename", "../filename", "filename",
         # filename>)  otherwise use <file>
         %include %INCLUDEFILE:<file>%

      Care should be taken to avoid spaces in the variable values.

   ecf file location algorithm
     :term:`ecflow_server` and job creation checking uses the following algorithm to locate the '.ecf' file corresponding to a :term:`task`.

     .. note::

         To search for files with a different extension, i.e. to look for python file '.py'. Override the :term:`ECF_EXTN` variable. Its default value is '.ecf'

     * :term:`ECF_SCRIPT`: First it uses the generated variable ECF_SCRIPT to locate the script.
       This variable is generated from: ECF_HOME/<path to task>.ecf
       Hence if the task path is /suite/f1/f2/t1, then ECF_SCRIPT=ECF_HOME/suite/f1/f2/t1.ecf

     * :term:`ECF_FETCH` (user variable): File is obtained from running the command after some postfix arguments are added. (Output of popen)

     * :term:`ECF_SCRIPT_CMD` (user variable): File is obtained from running the command. (Output of popen)

     * **ECF_FILES**: Second it checks for the user defined ECF_FILES variable. If defined the value of this variable must correspond to a directory. This directory is searched in reverse order.

      I.e. lets assume we have a :term:`task` /o/12/fc/model and ECF_FILES is defined as /home/ecmwf/emos/def/o/ECFfiles

      The ecFlow will use the following search pattern.

           #. /home/ecmwf/emos/def/o/ECFfiles/o/12/fc/model.ecf
           #. /home/ecmwf/emos/def/o/ECFfiles/12/fc/model.ecf
           #. /home/ecmwf/emos/def/o/ECFfiles/fc/model.ecf
           #. /home/ecmwf/emos/def/o/ECFfiles/model.ecf

      If the directory does not exist, the server will try variable substitution.  This allows additional configuration:

      .. code-block:: shell

            edit ECF_FILES /home/ecmwf/emos/def/o/%FILE_DIR:ECFfiles%

      The search can be reversed, by adding a variable **ECF_FILES_LOOKUP**, with a value of "prune_leaf" (from ecFlow 4.12.0). Then ecFlow will use the following search pattern.

         #. /home/ecmwf/emos/def/o/ECFfiles/o/12/fc/model.ecf
         #. /home/ecmwf/emos/def/o/ECFfiles/o/12/model.ecf
         #. /home/ecmwf/emos/def/o/ECFfiles/o/model.ecf
         #. /home/ecmwf/emos/def/o/ECFfiles/model.ecf

      However please be aware this will also affect the search in :term:`ECF_HOME`

     * :term:`ECF_HOME`: Thirdly it searches for the script in reverse order using :term:`ECF_HOME` (i.e like ECF_FILES). If this fails, than the :term:`task` is placed into the :term:`aborted` state. We can check that file can be located before loading the suites into the server.

     Note: The addition of variable with a name **ECF_FILES_LOOKUP** and value 'prune_leaf', affects the search in BOTH **ECF_FILES** and :term:`ECF_HOME`

     See also:

         * :ref:`tutorial-checking-job-creation`
         * :py:class:`ecflow.Defs.check_job_creation`

   ecf script
      The ecFlow script refers to an ‘.ecf’ file.

      The script file is transformed into the :term:`job file` by the :term:`job creation` process.

      The base name of the script file **must** match its corresponding :term:`task`. i.e t1.ecf , corresponds to the task of name 't1'.
      The script if placed in the ECF_FILES directory, may be re-used by multiple tasks belonging to different families,
      providing the :term:`task` name matches.

      The ecFlow script is similar to a UNIX shell script.

      The differences, however, includes the addition of “C” like pre-processing :term:`directives` and ecFlow :term:`variable`\ s.
      Also the script *must* include calls to the **init** and **complete** :term:`task command`\ s so that
      the :term:`ecflow_server` is aware when the job starts (i.e changes state to :term:`active`) and finishes (i.e changes state to :term:`complete`)

   ECF_BASENAME
      This is a generated :term:`variable`. It defines the base name of the :term:`node`, i.e. the node's own name without any path information.
      Together with :term:`ECF_DIRNAME`, it can be used to reconstruct the node's absolute path as ``%ECF_DIRNAME%/%ECF_BASENAME%``.

      This variable is available on all node types (:term:`suite`, :term:`family`, :term:`task`).

   ECF_DIRNAME
      This is a generated :term:`variable`. It defines the absolute path of the parent :term:`node`.
      For :term:`suite` nodes, which have no parent, ECF_DIRNAME is an empty string.
      Together with :term:`ECF_BASENAME`, it can be used to reconstruct the node's absolute path as ``%ECF_DIRNAME%/%ECF_BASENAME%``.

      This variable is available on all node types (:term:`suite`, :term:`family`, :term:`task`).

   ECF_DUMMY_TASK
      This is a user variable that can be added to :term:`task` to indicate that there is no
      associated :term:`ecf script` file.

      If this variable is added to :term:`suite` or :term:`family` then all child tasks are treated as dummy.

      This stops the server from reporting an error during :term:`job creation`.

   ECF_EXTN
      Defines the extension for the script that will be turned into a job file. This has a default value of '.ecf'. But could be any extension.This is used by the server as part of 'ecf file location algorithm'

   ECF_FETCH
      *Experimental*
      This is used to specify a command, whose output can be used as a job script. The ecFlow server will run the command with popen. Hence great care needs to be taken not to doom the server, with command that can hang. As this could severely affect servers ability to schedule jobs.

      .. code-block:: shell

         edit ECF_FETCH my_custom_cmd.sh

      After variable substitution, the server will add the following.

      .. code-block:: shell

         my_custom_cmd.sh -s <task_name>.<ECF_EXTN>   # to extract the script and create the job
         my_custom_cmd.sh -i                          # to extract the includes
         my_custom_cmd.sh -m <task_name>.<ECF_EXTN>   # to extract the manual, i.e. for display in the info tab
         my_custom_cmd.sh -c <task_name>.<ECF_EXTN>   # to extract the comments

      The output of running these commands (-s) is used to create the job.

   ECF_HOME
      This is user defined :term:`variable`; it has four functions:

      - it is used as a prefix portion of the path of the job files created by ecFlow server; see the description of the :term:`ECF_JOB` generated variable.
      - it is a default directory where ecFlow server looks for scripts (with file extension defined by :term:`ECF_EXTN`,default is .ecf); overridden by ECF_FILES user defined variable. See the "ecf file location algorithm" entry for more detail.
      - it is a default directory where ecFlow server looks for include files; overridden by :term:`ECF_INCLUDE` user defined variable. See the "directives" entry for more detail.
      - it is used as a default prefix portion of the job output path (the :term:`ECF_JOBOUT` generated variable); overridden by **ECF_OUT** user defined variable. See descriptions of :term:`ECF_JOBOUT` and :term:`ECF_OUT` variables for more detail.

   ECF_HOSTFILE
      ECF_HOSTFILE is an environment variable, used by the :term:`ecflow_client`, and specifies the path to a file containing
      alternative hosts to contact when the primary host is not responding.

      .. important::

         This configuration is, by default, only applicable to :term:`task commands <task command>`.
         But the behaviour can be customised by setting the environment variable ECF_HOSTFILE_POLICY.

   ECF_INCLUDE
      This is a user defined variable. It is used to specify directory locations, that are used to search for include files.

      .. code-block:: shell

         edit ECF_INCLUDE /home/fred/course/include           # a single directory
         edit ECF_INCLUDE /home/fred/course/include:/home/fred/course/include2:/home/fred/course/include_me  # set of directories to search

   ECF_JOB
       This is a generated :term:`variable`. If defines the path name location of the job file.

       The variable is composed as::

         ECF_HOME/ECF_NAME.job<ECF_TRYNO>

   ECF_JOB_CMD
      This :term:`variable` should point to a script that can submit the job. (i.e. to the queuing system, via, SLURM,PBS).

      The ecFlow server will detect abnormal termination of this command. Hence for errors in the job file, should call 'ecflow_client --abort", then exits cleanly.
      Otherwise server detects abnormal job termination, and abort flag is set. Which will prevent job re-queue(due to ECF_TRIES).

      If the job also sends an abort, zombies can be created. If ECF_JOB_CMD command fails, and the task is in a submitted state, then the task is set to the aborted state. However if the task was active or complete, then we do NOT abort the task. Instead the zombie flag is set. (since ecFlow 4.17.1)

      The server can record each command spawned, the variables used to render it and its termination in the log file, with credentials masked; see :ref:`ecflow_log_file_commands`.

   ECF_JOBOUT
      This is a generated :term:`variable`. This variable defines the path name for the job output file. The variable is composed as following.

      If :term:`ECF_OUT` is specified::

         ECF_OUT/ECF_NAME.ECF_TRYNO

      otherwise::

         ECF_HOME/ECF_NAME.ECF_TRYNO

   ECF_KILL_CMD
      User defined :term:`variable` defining the command run by :ref:`ecflow_client --kill <kill_cli>` to kill the job of a :term:`task`.

      The command typically refers to the remote id of the job, ``ECF_RID``, and writes its output to ``%ECF_JOB%.kill``, shown by ``ecflow_client --file=<path> kill``.

      The server can record each command spawned, the variables used to render it and its termination in the log file, with credentials masked; see :ref:`ecflow_log_file_commands`.

   ECF_LISTS
      This is the server variable. The variable specifies the path to the White list file. This file controls who has read/write access to the server via the :term:`user command`\ s.

      The user name can be found using linux, id command and is typically the login name. The file has a very simple format.

      The file path specified by ECF_LISTS environment, is read by the server on start up. The contents of the white list can be modified, and reloaded by the server. (However the path to the white-list file can NOT be modified after the server has started).

      If ECF_LISTS is not set, the server will look for a file named <host>.<port>.ecf.lists (i.e. my_host.3141.ecf.lists) in ECF_HOME. A relative path in ECF_LISTS is also relative to ECF_HOME.

      When a server :ref:`Permissions attribute <permissions_attribute>` is in force, it decides the access instead of the white list, although the file is still read at start-up; when ``/ecflow/server/whitelist/ignore`` is ``true``, the file is not read at all (see :ref:`permissions_attribute_modes`). Otherwise, if the file specified by ECF_LISTS or <host>.<port>.ecf.lists does not exist when the server starts, or lists no user, then all users will have read/write access to suites on the server. Special care must be taken, so that user reloading the white list file does not remove write access for the administrator.

      .. code-block:: shell
         :caption: Re-load white list file

          ecflow_client --help=reloadwsfile
          ecflow_client --reloadwsfile


      .. code-block:: shell
         :caption: Read write access for specific users

          4.4.14   # this is a comment, the first non-comment line must include a version.

          # These users have read and write access to the server
          uid1  # user uid1,uid2,cog have read and write access to the server
          uid2
          cog

          # Read only users
          -fred  # users fred,bill and jake have read only access
          -bill
          -jake


      .. code-block:: shell
         :caption: Example where all users have read access

          4.4.14   # this is a comment, the first non-comment line must include a version.

          # These users have read and write access to the server
          uid1  # user uid1,uid2,cog have read and write access to the server
          uid2
          cog

          # User with read access
          -*    # all users have read access

      .. code-block:: shell
         :caption: From ecFlow release 4.1.0, users can be restricted via node paths

          4.4.5
          fred             # has read /write access to all suites
          -joe             # has read access to all suites

          *  /x /y    # all users have read/write access to suites /x /y
          -* /w /z    # all users have read access to suites /w /z

          user1 /a,/b,/c  # user1 has read/write access to suite /a /b /c
          user2 /a
          user2 /b
          user2 /c       # user2 has read write access to suite /a /b /c
          user3 /a /b /c # user3 has read write access to suite /a /b /c

          -user4 /a,/b,/c  # user4 has read access to suite /a /b /c
          -user5 /a
          -user5 /b
          -user5 /c    # user5 has read access to suite /a /b /c
          -user6 /a /b /c   # user6 has read access to suite /a /b /c

   ECF_MICRO
      This is a generated :term:`variable`. The default value is %.
      This variable is used in :term:`variable substitution` during command invocation and
      default directive character during :term:`pre-processing`.
      It can be overriden, but must be replaced by a single character.

   ECF_NAME
      This is a generated :term:`variable`. It defines the path name of the :term:`task`. It will typically be used inside script file, referring to the corresponding task.

      .. code-block:: shell
         :caption: t1.ecf

          %include <head.h>
          ....
          ecflow_client --alter change variable "fred" "bill" %ECF_NAME% # change variable on corresponding task
          ...
          %include <tail.h>


   ECF_NO_SCRIPT
      This is a user :term:`variable`, that can be added to a :term:`node` (introduced with ecFlow release 4.3.0). It is used to inform the ecflow_server that there is **no SCRIPT** associated with a task. However unlike ECF_DUMMY_TASK, the task can still be submitted provided the :term:`ECF_JOB_CMD` is set up.

      This is suitable for very **lightweight** tasks that want to minimize latency. The output can still be seen, if it is redirected  to :term:`ECF_JOBOUT`. Care must be taken to ensure the path  to ecflow_client is accessible.

      .. code-block:: shell
         :caption: ECF_NO_SCRIPT examples

         family no_script
         edit ECF_NO_SCRIPT "1"  # the server will not look for .ecf files
         edit ECFLOW_CLIENT ecflow_client
         edit DIROUT %VERBOSE%
         edit SILENT ""
         edit VERBOSE " > %ECF_JOBOUT 2>&1"

         task non_script_task
            edit ECF_JOB_CMD "export ECF_PASS=%ECF_PASS%;export ECF_PORT=%ECF_PORT%;export ECF_HOST=%ECF_HOST%;export ECF_NAME=%ECF_NAME%;export ECF_TRYNO=%ECF_TRYNO%; %ECF_CLIENT% --init=$$; echo 'test test_ecf_no_script' %DIROUT% && %ECF_CLIENT% --complete"
            # this command is not expected to fail. hence no error handling.(i.e.. will stay active)

         task ecf_no_script
         edit ECF_JOB_CMD "ecf_no_script --pass %ECF_PASS% --host %ECF_HOST% --port %ECF_PORT% " # %DIROUT%
         # ecf_no_script contains init, complete, call to ecflow_client and trapping to raise abort
         # use this approach for robust error handling

         task ymd2jul
         edit ECF_JOB_CMD "ECF_PASS=%ECF_PASS% ECF_NAME=%ECF_NAME% /usr/local/bin/ymd2jul.sh -p %ECF_PORT% -n %ECF_HOST% -r /%SUITE%/%FAMILY% -y %YMD% > %ECF_JOBOUT% 2>&1 &"
         # /usr/local/bin/ymd2jul.sh can be called on command line or as ecflow_client
         endfamily

   ECF_OUT
      This is user/suite variable that specifies a directory PATH. It controls the location of job output (stdout and stderr of the process) on a remote file system. It provides an alternate location for the job and cmd output files. If it exists, it is used as a base for :term:`ECF_JOBOUT`, but it is also used to search for the output by ecFlow, when asked by :term:`ecflow_ui`/:term:`ecflow_client`. If the output is in ECF_OUT/ECF_NAME.ECF_TRYNO  it is returned, otherwise ECF_HOME/ECF_NAME.ECF_TRYNO is used.

      The user must ensure that all the directories exists, including :term:`suite`/:term:`family`. If this is not done, you may well find task remains stuck in a submitted state. At ECMWF our submission scripts will ensure that directories exists.

   ECF_PASS
      This is a generated :term:`variable`. During job generation process in the server, a unique password is generated and stored in the task. It then replaces %ECF_PASS% in the scripts(.ecf), with the actual value. When the job runs, ecflow_client reads this, as an environment variable, and passes it to the server. The server then compares this password with the one held on the task. This is used as a part of the authentication for task commands, and is used to detect zombies.

      The authentication process can be  bypassed, and allow the job to proceed (i.e.. when the user is sure that there is only a single process, trying to communicate with the server), by adding it as a user variable. i.e.:

      .. code-block:: shell

         ecflow_client --alter add variable ECF_PASS FREE  <path to task>

      This functionality is also available in the GUI. Select a task,  RMB > Special >Free password. However it is important not leave this in place, as it will always bypass the authentication. Just delete the variable.

   ECF_PASSWD
      This is an environment variable, which points to a password file for both client and server. This enables password based authentication for ecFlow :term:`user command`\ s.

      When the variable is unset, the client reads ``$HOME/.ecflowrc/ecf.passwd`` (when ``HOME`` is an absolute path), and the server reads ``<host>.<port>.ecf.passwd`` in the directory where it runs. Setting the variable to an empty value stops the client from reading any password file; the empty value is for the client only, since a server refuses to start with it. ECF_CUSTOM_PASSWD selects, in the same way, the password file of a custom user, with the client default ``$HOME/.ecflowrc/ecf.custom_passwd``. See :ref:`black_list_file`.

      .. code-block:: shell
         :caption: Example client password file. The same file can be used for multiple servers

         4.5.0
         # <user> <host> <port> <passwd>
         user1 machine1 3141 xxxty
         user1 machine2 3142 shhert

      .. code-block:: shell
         :caption: Example server password file for machine1 and port 3141

         4.5.0
         user1 machine1 3141 xxxty
         user2 machine1 3141 bbsdd7

      The server administrator needs to set Unix file permissions, so that this file is only readable by ecFlow server and the administrator.

   ECF_SCRIPT
       This is a generated :term:`variable`. If defines the path name for the :term:`ecf script`

   ECF_SCRIPT_CMD
      *Experimental*

      This allows the output of running a command to be treated as a script. The command is run after variable substitution. The output is obtained from running the system function popen in the server. Great care should be taken when running this command, to ensure errors in the command do not crash the server. This approach could be used for short lived tasks, where extremely low latency is required. Commands that take more than 20s can interfere with job scheduling and should be avoided. Could possibly be used to checkout a script from a version control system.

      If the output contains %include,%manual,%noop they are treated in the same manner as a normal '.ecf' script.

      .. code-block:: shell
         :caption: Here the output of the 'cat' command is treated as a script

         suite test
            family family
               task check
                  edit ECF_SCRIPT_CMD "cat /tmp/ECF_SCRIPT_CMD/family/check.ecf"
               task t1
                  trigger check == complete
                  edit ECF_SCRIPT_CMD "cat /tmp/ECF_SCRIPT_CMD/family/t1.ecf"
            endfamily
         endsuite

   ECF_STATUS_CMD
      User defined :term:`variable` defining the :ref:`ecflow_client --status <status_cli>` command. It invokes a user-supplied (shell) command that queries the status of the job.

      The command should be written in such a way that the output is written to %ECF_JOB%.stat, and if the script determines that the job is not active, it should abort the task in ecflow. This command can be particularly useful when nodes on the supercomputer go down, and we don't know the true state of the jobs.

      The status command can be invoked from the :ref:`ecflow_cli` and :ref:`ecflow_ui`. If applied to a :term:`family` or :term:`suite`, the command will be run hierarchically. In :ref:`ecflow_ui` use the Status tab in the Info panel or use Special > Status from the node context menu to run it and see the output.

      The code below allows the output of the status command to be shown by the ``--file`` command on the command line, and automatically via the Status tab in :ref:`ecflow_ui`:

      .. code-block:: shell

         suite s1
            edit ECF_STATUS_CMD /home/ma/emos/bin/ecfstatus  %USER% %HOST% %ECF_RID% %ECF_JOB% > %ECF_JOB%.stat 2>&1
         ....
         endsuite

      .. code-block:: shell
         :caption: Invoking status cmd, from the command line

         ecflow_client --status=/s1/f1/t1     # ECF_STATUS_CMD should output to %ECF_JOB%.stat
         ecflow_client --file=/s1/f1/t1 stat  # Return contents of %ECF_JOB%.stat file"

      The server can record each command spawned, the variables used to render it and its termination in the log file, with credentials masked; see :ref:`ecflow_log_file_commands`.

   ECF_TIMEOUT
      ECF_TIMEOUT is an environment variable, used by the :term:`ecflow_client`, and specifies how much time
      (measured in seconds) a command continues to try contacting the server(s) before giving up.

      .. important::

         This timeout applies to the commands that retry, which are:

         - :term:`task commands <task command>`;
         - user commands, when ECF_HOSTFILE_POLICY is set to ``all``.

      The limit is checked after each round of attempts, so a command can exceed it by the duration of one
      round. Each attempt is limited by the timeout of each of its steps (see ECF_CONNECT_TIMEOUT).

      The task command :code:`wait` keeps waiting for as long as the server reports that its expression does
      not hold; ECF_TIMEOUT does not limit that wait.

      When ECF_TIMEOUT is not set, the client uses the default value of 1 hour (3600 seconds).
      The minimum value allowed is 60 seconds, while the maximum value is 24 hours (86400 seconds).
      If a value outside this range is specified, it will be adjusted to the nearest limit.

      .. warning::
         *Changed in version 5.20.0*:
         The default value was reduced from 24 hours (86400 seconds).

      When the client is unable to contact the server within the timeout period, it will exit with an error code.

   ECF_TRIES
      This is generated variable added at the server level with a default value of 2.  It can be overridden by the user and controls the number of times job should re-run should it abort. Provided:

      - the task/job has NOT been killed(user action)
      - the job process (created from .ecf or .py) exited cleanly and not with exit 1 || sys.exit(1) as process death is captured by the server. Always ensure your script exits cleanly. i.e. exit(0)
      - the task has NOT been set to abort by the user(user action)
      - job creation has not failed . i.e. task pre-processing(include file expansion,variable - substitution, change of file permission for job file)
      - the value of the variable ECF_TRIES must be convertible to an integer.

      Please note this allows your scripts to be self-aware of the number times it is being run. i.e.:

       .. code-block:: shell
         :caption: task.ecf

          %include <head.h>
          "echo do some work\n";
          if [ %ECF_TRYNO% -eq 1 ] ; then
             echo "first attempt"
             .....
          fi
          if [ %ECF_TRYNO% -eq 2 ] ; then
             echo "first attempt failed, trying a different approach, clean data, etc"
             .....
          fi
          %include <tail.h>

   ECF_TRYNO
      This is a generated :term:`variable` that is used in file name generation.
      It represents the current try number for the :term:`task`.

      After **begin** it is set to 1. The number is advanced if the job is re-run.
      It is re-set back to 1 after a re-queue.
      It is used in output and :term:`job file` numbering.
      (i.e It avoids overwriting the :term:`job file` output during multiple re-runs)

   ECF_ZOMBIE_TIMEOUT
      ECF_ZOMBIE_TIMEOUT is an environment variable used by the :term:`ecflow_client`, and that specifies how much time
      (measured in seconds) a *zombie* task command will continue to try contacting the server(s) before giving up.

      .. important::

         This timeout is only applicable to :term:`task commands <task command>`.

      A task command knows that the related :term:`task` has been deemed a :term:`zombie`, because the reply from
      the server includes a *zombie* flag. When the client receives this flag, it will used ECF_ZOMBIE_TIMEOUT (instead of ECF_TIMEOUT).

      The ECF_ZOMBIE_TIMEOUT, in combination with the attempt to contact all hosts in ECF_HOSTFILE, allows a :term:`zombie`
      task from being adopted by another server. This can be particularly useful in cases where the server has been restarted,
      and the client is trying to contact an old server.

      When ECF_ZOMBIE_TIMEOUT is not set, the client uses the default value of 30 minutes (1800 seconds).
      The minimum value allowed is 60 seconds, while the maximum value is 24 hours (86400 seconds).
      If a value outside this range is specified, it will be adjusted to the nearest limit.

      .. warning::
         *Changed in version 5.20.0*:
         The default value was reduced from 12 hours (43200 seconds).

      The ECF_TIMEOUT limit applies to every task command, including those flagged as zombies; a zombie task
      command therefore gives up after the smaller of ECF_TIMEOUT and ECF_ZOMBIE_TIMEOUT.

   ecFlow
      Is the ECMWF work flow manager.

      A general purpose application designed to schedule a large number of
      computer process in a heterogeneous environment.

      Helps computer jobs design, submission and monitoring both in
      the research and operation departments.

   ecflow_client
      This executable provides the ecFlow :ref:`ecflow_cli`; it is used for all communication with the :term:`ecflow_server`.

      To see the full range of commands that can be sent to the :term:`ecflow_server` type the following in a UNIX shell:

      .. code-block:: shell

         ecflow_client --help

      This functionality is also provided by the :ref:`python_api` and the :ref:`rust_api`.

      The following variables affect the execution of ecflow_client.

      Since the :term:`ecf script` can call ``ecflow_client`` (i.e :term:`task command`) then typically
      some are set in an include header.

      .. list-table:: Environment variables used by *ecflow_client*
         :header-rows: 1
         :widths: 20 80

         * - Variable
           - Description

         * - ECF_HOST

             (User + Task)
           - The name of the :term:`ecflow_server` host

             |

             .. code-block:: shell

                # Export variable
                export ECF_HOST=machine1
                ecflow_client <cmd>

                # Or, use the command line option
                ecflow_client --host machine1 <cmd>

             |

             :Default: ``localhost``

         * - ECF_PORT

             (User + Task)
           - The port on the :term:`ecflow_server` host

             |

             .. code-block:: shell

                # Export variable
                export ECF_PORT=1234
                ecflow_client <cmd>

                # Or, use the command line option
                ecflow_client --port 3141 <cmd>

             |

             :Default: ``3141``

         * - NO_ECF

             (User + Task)
           - Speficies if client terminates immediately with success
             (to allow the scripts to be tested independently from the server)

             |

             .. code-block:: shell

               # To terminate immediately
               # with a success code
               export NO_ECF=1

             |

             :Default: not set (the client contacts the server)

         * - ECF_DENIED

             (User + Task)
           - Specifies if client terminates with error when the server denies contacts,
             in order to avoid waiting for ECF_TIMEOUT.

             |

             .. code-block:: shell

               # To terminate immediately
               # with an error code
               # when server denies contact
               export ECF_DENIED=1

             |

             :Default: not set (the client keeps retrying until ECF_TIMEOUT is reached)

         * - ECF_SSL

             (User + Task)
           - Enables secure communication between server and client.

             |

             The recommended setting, ``ECF_SSL=X``, searches for the
             server-specific ``<host>.<port>.crt`` first, falling back to
             ``server.crt`` if it is absent. The directory defaults to
             ``$HOME/.ecflowrc/ssl/`` and can be overridden with ``ECF_SSL_DIR``.
             ``ecflow_ui`` always uses this specific-first strategy and
             ignores ``ECF_SSL``.

             |

             Shared certificates should be avoided. Use ``ECF_SSL=1`` only
             when a shared certificate is intentional. For compatibility,
             ``1`` or an empty value searches for ``server.crt`` first,
             falling back to ``<host>.<port>.crt`` if the shared file is absent.
             Any other value behaves like ``X``; it does not specify a
             certificate path.

             |

             Secure communication can also be activated using the :code:`ecflow_client --ssl ...` option.
             When using the ``--ssl`` option, if ``ECF_SSL`` is not explicitly specified, ``ECF_SSL=X`` is assumed.

             |

             .. code-block:: shell

               # Recommended: prefer a server-specific certificate
               export ECF_SSL=X

               # Only for intentionally shared certificates
               export ECF_SSL=1 # or empty value

             |

             :Default: not set (communication is not secured)
             :Values: ``1`` or empty, to prefer the shared certificate; any other value, to prefer the server-specific certificate

         * - ECF_SSL_DIR

             (User + Task)
           - Overrides the certificate directory for ``ecflow_client``,
             ``ecflow_ui`` and the Python ``Client``. A trailing ``/`` is optional. It does not enable
             SSL or change certificate selection.

             |

             :Default: ``$HOME/.ecflowrc/ssl/``

         * - :term:`ECF_NAME`

             (Task only)
           - The path to the task

             |

             **This variable is mandatory for task commands**

             |

             The value is used by the server to identify the task, and is provided by the server (%ECF_NAME%) to be used in variable substitution in the script.

             .. code-block:: shell

                /suite/family/task

             |

             :Default: none (mandatory for task commands)

         * - :term:`ECF_PASS`

             (Task only)
           - The password of the task.

             |

             **This variable is mandatory for task commands**

             |

             The value is used by the server to identify the task, and is provided by the server (%ECF_PASS%) to be used in variable substitution in the script.

             |

             :Default: none (mandatory for task commands)

         * - ECF_RID

             (Task only)
           - The remote id of the task.

             |

             **This variable is mandatory for task commands**

             |

             The value is used by the server to identify the task, and is provided by the server (%ECF_RID%) to be used in variable substitution in the script.

             |

             :Default: none (mandatory for task commands)

         * - :term:`ECF_TRYNO`

             (Task only)
           - The number of times the task has run.

             |

             This value is provided by the server (%ECF_TRYNO%) and used in job/output file name generation.

             |

             :Default: none (mandatory for task commands)

         * - ECF_HOSTFILE

             (User + Task)
           - The path to the file that lists alternate hosts to try, if connection to main host fails

             |

             .. code-block:: shell

                $HOME/.echostfile

             |

             :Default: not set (no alternate hosts are tried)

         * - ECF_HOSTFILE_POLICY

             (User + Task)
           - The policy indicates when to perform retry based on the ECF_HOSTFILE.
             With the policy "task", the retry is only performed for task commands.
             With the policy "all", the retry is performed for both task and user commands (including :code:`ping`).

             |

             .. code-block:: shell

               # To apply retry policy only to task commands
               export ECF_HOSTFILE_POLICY=task

               # To apply retry policy to all commands
               export ECF_HOSTFILE_POLICY=all

             |

             :Default: ``task``
             :Values: ``task``, ``all``

         * - ECF_TIMEOUT

             (Task, and User with ECF_HOSTFILE_POLICY=all)
           - Maximum time (in seconds) for the client to perform operations (e.g. :code:`init`, :code:`abort`, :code:`complete`) with the server before giving up.

             |

             This limit applies to all task commands, and user commands that have ECF_HOSTFILE_POLICY set to "all". When the client is unable to contact the server within the timeout period, it will exit with an error code.

             |

             .. code-block:: shell

               # To wait a maximum of 2 hours
               export ECF_TIMEOUT=7200

             |

             :Default: ``3600`` seconds (1 hour); before version 5.20.0, 86400 seconds (24 hours)
             :Range: ``60`` to ``86400`` seconds (24 hours); a value outside the range is adjusted to the nearest limit

         * - ECF_CONNECT_TIMEOUT

             (User + Task)
           - Maximum time (in seconds) for each step of an exchange of the client with the server: connecting, sending the request, and receiving the reply.

             |

             When set to ``0``, the timeout of the command in use applies, for example:

             - ``10`` seconds for :code:`ping`
             - ``60`` seconds for most user commands
             - ``190`` seconds for task commands

             See :ref:`client_command_timeouts` for the complete list.

             |

             The timeout applies to each step separately, and again to each address tried when the host name resolves to several addresses.
             For HTTP and HTTPS, it limits each wait for data, rather than the whole step.
             How long a command keeps retrying is limited by ECF_TIMEOUT.

             |

             .. code-block:: shell

               # To give up on each step after 5 seconds
               export ECF_CONNECT_TIMEOUT=5

             |

             :Default: ``0`` seconds (the timeout of the command in use applies)

         * - ECF_ZOMBIE_TIMEOUT

             (Task only)
           - Maximum time (in seconds) for the client to perform operations (e.g. :code:`init`, :code:`abort`, :code:`complete`) to get a reply from the server.

             |

             This limit applies to task commands that have been marked as zombies by the server. When the client is unable to contact the server within the timeout period, it will exit with an error code.
             Since the ECF_TIMEOUT limit also applies to zombie task commands, the effective limit is the smaller of the two.

             |

             .. code-block:: shell

               # To wait a maximum of 10 minutes
               export ECF_ZOMBIE_TIMEOUT=600

             |

             :Default: ``1800`` seconds (30 minutes); before version 5.20.0, 43200 seconds (12 hours)
             :Range: ``60`` to ``86400`` seconds (24 hours); a value outside the range is adjusted to the nearest limit

         * - :term:`ECF_PASSWD`

             (User only)
           - The path to the user password file

             |

             .. code-block:: shell

               # Either export variable
               export ECF_PASSWD=ecf.passwd
               ecflow_client <comand>

               # Or, use the command line option
               ecflow_client --password <password> <comand>

             |

             :Default: not set: the client reads ``$HOME/.ecflowrc/ecf.passwd``, when ``HOME`` is an absolute path and the file exists; an empty value reads no file, and is for the client only: a server refuses to start with it
         * - ECF_CUSTOM_PASSWD

             (User only)
           - The path to the password file of a custom user, given by ECF_USER or ``--user``

             |

             .. code-block:: shell

               export ECF_CUSTOM_PASSWD=/path/to/ecf.custom_passwd
               ecflow_client --user user_name <command>

             |

             :Default: not set: the client reads ``$HOME/.ecflowrc/ecf.custom_passwd``, when ``HOME`` is an absolute path and the file exists; an empty value reads no file, and is for the client only: a server refuses to start with it

         * - ECF_USER

             (User only)
           - The user name to authenticate with the server.

             |

             When user need to pose as another user, i.e. when users id on the client machine, doesn't  match his id on the remote server. Requires password file.

             |

             .. code-block:: shell

                # Either export variable
                export ECF_USER=user_name
                ecflow_client <comand>

                # Or, use the command line option
                ecflow_client --user user_name <comand>

             |

             :Default: not set (the login name of the current user is used)

   ecflow_server
      This executable is the server.

      It is responsible for :term:`scheduling` the jobs and responding to :term:`ecflow_client` requests

      Multiple servers can be run on the same machine/host providing they are assigned a unique port number.

      The server records all requests in the log file.

      The server will periodically (see ECF_CHECKINTERVAL) write out a :term:`check point` file.

      The following environment variables control the execution of the server and may be set before the start of the server.
      ecflow_server will start happily with out any of these variables being set, since all of them have default values.

      .. list-table:: Environment variables used by *ecflow_server*
         :header-rows: 1
         :widths: 20 80

         * - Variable
           - Description

         * - :term:`ECF_HOME`
           - The home for all the :term:`ecFlow` files.

             |

             :Default: ``.`` (the current working directory)

         * - ECF_PORT
           - The server port number.

             |

             :Default: ``3141``

         * - ECF_LOG
           - The path to the log (or history) file

             |

             :Default: ``<host>.<port>.ecf.log``, in the directory where the server is running

         * - ECF_CHECK
           - The path to the checkpoint file

             |

             :Default: ``<host>.<port>.ecf.check``, under ECF_HOME

         * - ECF_CHECKOLD
           - The path to the backup checkpoint file

             |

             :Default: ``<host>.<port>.ecf.check.b``, under ECF_HOME

         * - ECF_CHECKINTERVAL
           - The interval (in seconds) to save :term:`check point` file

             |

             :Default: ``120`` seconds
             :Range: any positive integer

         * - ECF_LISTS
           - The white list file, used for authorization purposes (i.e. control read/write access).

             |

             :Default: ``<host>.<port>.ecf.lists``, in the directory where the server is running

         * - ECF_TASK_THRESHOLD
           - The threshold (in milliseconds) to report all task that take longer than given threshold.

             |

             *Used to debug/instrument, those scripts that are very large*.

             |

             :Default: ``4000`` milliseconds

         * - :term:`ECF_PASSWD`
           - The path to server password file, used to authenticate :term:`user commands <user command>`.

             |

             :Default: ``<host>.<port>.ecf.passwd``, in the directory where the server is running


         * - ECF_CUSTOM_PASSWD
           - The path to server password file, used to authenticate :term:`user commands <user command>`.

             |

             :Default: ``<host>.<port>.ecf.custom_passwd``, in the directory where the server is running

         * - ECF_PRUNE_NODE_LOG
           - The age (in days) beyond which the node log history is pruned when the checkpoint file is loaded.

             |

             Setting the variable to 0 means that all history is preserved, at the cost of increasing server memory and the time taken to write the checkpoint file.

             |

             .. code-block:: shell

                # Preserve 40 days of history
                export ECF_PRUNE_NODE_LOG=40

                # Preserve all history
                export ECF_PRUNE_NODE_LOG=0

             |

             :Default: ``30`` days
             :Values: ``0`` to preserve all history

         * - ECF_SSL
           - Enable secure communication between server and client.

             |

             The recommended setting, ``ECF_SSL=X``, searches for the
             server-specific ``<host>.<port>.crt`` first, falling back to
             ``server.crt`` if it is absent. The directory defaults to
             ``$HOME/.ecflowrc/ssl/`` and can be overridden with ``ECF_SSL_DIR``.

             |

             Shared certificates should be avoided. Use ``ECF_SSL=1`` only
             when a shared certificate is intentional. For compatibility,
             ``1`` or an empty value searches for ``server.crt`` first,
             falling back to ``<host>.<port>.crt`` if the shared file is absent.
             Any other value behaves like ``X``; it does not specify a
             certificate path.

             |

             Secure communication can also be activated using the :code:`ecflow_server --ssl ...` option.
             When using the ``--ssl`` option, if ``ECF_SSL`` is not explicitly specified, ``ECF_SSL=X`` is assumed.

             |

             Consider using `ecflow_start.sh -s` to start the server with SSL support.

             |

             :Default: not set (communication is not secured)
             :Values: ``1`` or empty, to prefer the shared certificate; any other value, to prefer the server-specific certificate

             |

             .. code-block:: shell

                # Recommended: prefer a server-specific certificate
                export ECF_SSL=X

                # Only for intentionally shared certificates
                export ECF_SSL=1 # or empty value

         * - ECF_SSL_DIR
           - Overrides the SSL certificate directory for ``ecflow_server``,
             including the associated key and TLS parameter files. A trailing
             ``/`` is optional. Setting the variable does not enable SSL.

             |

             :Default: ``$HOME/.ecflowrc/ssl/``


      The server can be in several states. The default when first started is :term:`halted`, See :term:`server states`

   ecflow_ui
      ecflow_ui executable in the new GUI based client. It is used to visualise and monitor the hierarchical structure of the :term:`suite definition`.

   event
      The purpose of an event is to signal partial completion of a :term:`task` and to be able to
      trigger another job which is waiting for this partial completion.

      Only tasks can have events and they can be considered as an attribute of a :term:`task`.

      There can be many events and they are displayed as nodes.

      The event is updated by placing the ``--event`` :term:`task command` in a :term:`ecf script`.

      An event has a number and possibly a name. If it is only defined as a number,
      its name is the text representation of the number without leading zeroes.

      See also:

      .. list-table::

         * - :ref:`ecflow_cli`
           - :ref:`event_cli`
         * - :ref:`python_api`
           - :py:class:`ecflow.Event`, :py:class:`ecflow.Node.add_event`
         * - :ref:`rust_api`
           - :ref:`Client::child_event <rust_client_child_event>`
         * - :ref:`grammar`
           - :ref:`event <attr-event>`

      Events can be referenced in :term:`trigger` and :term:`complete expression` s.

   extern
      An extern declares the presence of a :term:`node` (or node attribute) so that it can
      be included in a :term:`trigger` expression. The extern declaration informs that this
      *object* is guaranteed, by the user, to exist in the server even if not present in the local
      :term:`suite definition`.

      The objects declared as extern are usually in another :term:`suite`; but, if the user has
      partially defined a suite (e.g. just a specific family, to be replaced), the extern can also
      declare a *local* object.

      All :term:`nodes <node>` in :term:`triggers <trigger>` must be known to :term:`ecflow_server`
      by the end of the load command. No :term:`dependencies` are allowed unless the names of the
      objects are declared as extern.
      An extern :term:`trigger` reference is considered *unknown* if it is not defined when the
      :term:`trigger` is evaluated.

      See :ref:`extern <attr-extern>` in grammar.

      .. important::
         The use of cross-suite :term:`dependencies` is strongly discouraged.

         Suites and families that depend on each other should be placed in a single :term:`suite`.
         Whenever cross-suite dependencies are needed, consider merging the suites together by
         turn each suite into a top-level family under a merging suite.

   family
      A family is an organisational entity that is used to provide hierarchy and grouping.
      It consists of a collection of :term:`task`\ s and families.

      Typically you place tasks that are related to each other inside the same family, analogous to the way you
      create directories to contain related files.
      For python see :py:class:`ecflow.Family`. For BNF see :ref:`family <node-family>`

      It serves as an intermediate :term:`node` in a :term:`suite definition`.

   generic
      A generic attribute associates a name to a set of generic string values, and is used to gracefully indicate
      the presence of unknown attributes in the suite definition.

      This kind of attribute is used to allow the introduction of future attributes without requiring an API change.
      When an older version of ecflow encounters a new/unknown attribute, the attribute is automatically converted
      into a generic attribute.

      .. warning::

         The user is strongly advised not to include generic attributes in suite definitions.

   halted
      Is a :term:`ecflow_server` state. See :term:`server states`.

   hybrid clock
      A hybrid :term:`clock` is a complex notion: the date and time are not connected.

      The date has a fixed value during the complete execution of the :term:`suite`.
      This will be mainly used in cases where the suite does not :term:`complete` in less than 24 hours.
      This guarantees that all tasks of this suite are using the same :term:`date`.
      On the other hand, the time follows the time of the machine.

      Hence the :term:`date` never changes unless specifically altered or unless the suite restarts,
      either automatically or from a begin command.

      Under a hybrid :term:`clock` any :term:`node` held by a :term:`date` or :term:`day` dependency
      will be set to complete at the beginning of the suite. (i.e without its job ever running).
      Otherwise the :term:`suite` would never :term:`complete`.

   inlimit
      The inlimit works in conjunction with :term:`limit`/:py:class:`ecflow.Limit` for providing simple load management. inlimit is added to the :term:`node` that needs to be limited.

      .. code-block:: shell
         :caption: Limiting tasks, only allow 5 tasks to run in parallel

         suite suite
            limit disk 100
            family anon
               inlimit /suite:disk 5
               task t1
               ...
               task t100
            endfamily
         endsuite

      .. code-block:: shell
         :caption: Limiting Families, only two families can run in parallel. The tasks are unconstrained

            suite test
               limit fam 2
               family f1
                  inlimit -n fam
                  task t1
                  ....
               endfamily
               family f2
                  inlimit -n fam
                  task t1
                  ....
               endfamily
               family f3
                  inlimit -n fam
                  task t1
                  ....
               endfamily
            endsuite

      .. code-block:: shell
         :caption: Limit submission

            # Hence we could have more than 2 active jobs, since we are only control the number in the submitted state.
            # If we removed the -s then we can only have two active jobs running at one time
            suite test_limit_on_submission
               limit disk 2
               family anon
                  inlimit -s disk   # Inlimit submission
                  task t1
                  task t2
                  ....
               endfamily
            endsuite

      See also:

      .. list-table::

         * - :ref:`python_api`
           - :py:class:`ecflow.InLimit`, :py:class:`ecflow.Node.add_inlimit`
         * - :ref:`grammar`
           - :ref:`inlimit <attr-inlimit>`

   job creation
      Job creation or task invocation can be initiated manually via :term:`ecflow_ui` but also by
      the :term:`ecflow_server` during :term:`scheduling` when a :term:`task` (and *all* of its parent :term:`node` s) is free of its :term:`dependencies`.

      The process of job creation includes:

      - Generating a unique password :term:`ECF_PASS`, which is placed in :term:`ecf script` during :term:`pre-processing`.

      - Locating :term:`ecf script` files , corresponding to the :term:`task` in the :term:`suite definition`, See :term:`ecf file location algorithm`

      - :term:`pre-processing` the contents of the :term:`ecf script` file

      The steps above transforms an :term:`ecf script` to a :term:`job file` that can be submitted by
      performing :term:`variable substitution` on the :term:`ECF_JOB_CMD` :term:`variable` and invoking the command.

      The running jobs will communicate back to the :term:`ecflow_server` by calling :term:`task command`\ s.

      This causes :term:`status` changes on the :term:`node`\ s in the :term:`ecflow_server` and flags can be set
      to indicate various events.

      If a :term:`task` is to be treated as a dummy task (i.e. is used as a scheduling task) and is not meant to
      to be run, then a variable of name :term:`ECF_DUMMY_TASK` can be added:

      .. code-block:: shell

            task.add_variable("ECF_DUMMY_TASK","")


   job file
      The job file is created by the :term:`ecflow_server` during :term:`job creation` using the :term:`ECF_TRYNO` :term:`variable`

      It is derived from the :term:`ecf script` after expanding the pre-processing :term:`directives`.

      It has the form <task name>.job<:term:`ECF_TRYNO`>", i.e. t1.job1.

      Note job creation checking will create a job file with an extension with zero. i.e '.job0'. See :py:class:`ecflow.Defs.check_job_creation`

      When the job is run the output file has the :term:`ECF_TRYNO` as the extension.
      i.e t1.1 where 't1' represents the task name and '1' the :term:`ECF_TRYNO`

   label
      A label has a name and a value and is a way of **displaying** information in :term:`ecflow_ui`

      By placing a label :term:`task command`\ s in the :term:`ecf script` the user can be informed about progress
      in :term:`ecflow_ui`.

      Labels can be added to family nodes. To change the labels, scripts should use:

      .. code-block:: shell

         ecflow_client --alter change label <label_name> <new_value> /path/to/family_node/with/label

      If the label :term:`task command`\ s results in a :term:`zombie` then the default action if for the server to **fob**, this allows the ecflow_client command to exit normally. (i.e. without any errors). This default can be overridden by using a :term:`zombie` attribute.

      The default value of a label must not contain a double quote followed by blanks and a hash character (the sequence ``" #``); the current value has no such restriction, although one that itself contains ``" # "`` is read correctly but logged as a warning. See the limitations described for the :ref:`label <label>` attribute.

      .. list-table::

         * - :ref:`ecflow_cli`
           - :ref:`label_cli`, :ref:`add_cli`, :ref:`alter_cli`
         * - :ref:`python_api`
           - :py:class:`ecflow.Label`, :py:class:`ecflow.Node.add_label`
         * - :ref:`rust_api`
           - :ref:`Client::child_label <rust_client_child_label>`, :ref:`Client::alter <rust_client_alter>`
         * - :ref:`grammar`
           - :ref:`label <attr-label>`

   late
      Define a tag for a node to be late. A node can only have **one** late attribute. The late attribute only applies to a task. You can define it on a Suite/Family in which case it will be inherited. Any late defined lower down the hierarchy will override the aspect(submitted,active, complete) defined higher up.

      Command options:

      * -s submitted: The time node can stay submitted (format ``[+]hh:mm``). submitted is always relative, so + is simple ignored, if present. If the node stays submitted longer than the time specified, the late flag is set
      * -a active: The time of day the node must have become active (format ``hh:mm``). If the node is still queued or submitted, the late flag is set
      * -c complete: The time node must become complete (format ``{+}hh:mm``). If relative, time is taken from the time the node became active, otherwise node must be complete by the time given.

      .. code-block:: shell

         suite late
            family familyName
               task t1
                     late -s +00:15 -a 20:00 -c +02:00
               task t2
                     late -a 20:00 -c +02:00 -s +00:15
               task t3
                     late -c +02:00 -a 20:00  -s +00:15
               task t4
                     late  -s 00:02 -c +00:05
               task t5
                     late  -s 00:01 -a 14:30 -c +00:01
            endfamily
         endsuite

      Suites cannot be late, but you can define a late tag
      for submitted in a suite, to be inherited by the families and tasks.
      When a node is classified as being late, the only action :term:`ecflow_server` takes is to set a flag.
      :term:`ecflow_ui` will display these alongside the :term:`node` name as an icon (and optionally pop up a window).

      .. code-block:: shell

         suite late
            late -s +00:15    # report late for all task taking longer than 15 minutes in submitted state
            family familyName
               late -c +02:00 # all tasks that take longer than 2 hours to complete should raise a late flag
               task t1
                     # effective late -s +00:05 -c +02:00
                     late -s +00:05
               task t2
                     # effective late  -s +00:15 -c +02:00
               task t5
                     # effective late  -c +03:00 -a 18:00 -s +00:15
                     late -c +03:00 -a 18:00
            endfamily
         endsuite

      The late attribute can be added/deleted to any suite/family/task.

      .. code-block:: shell

         ecflow_client --alter add    late "-s 00:15" <path-to-node>
         ecflow_client --alter change late "-s 00:01 -a 14:30 -c +00:01" <path-to-node>
         ecflow_client --alter delete late

      See also:

      .. list-table::

         * - :ref:`ecflow_cli`
           - :ref:`add_cli`, :ref:`alter_cli`
         * - :ref:`python_api`
           - :py:class:`ecflow.Late`, :py:class:`ecflow.Node.add_late`
         * - :ref:`rust_api`
           - :ref:`Client::alter <rust_client_alter>`
         * - :ref:`grammar`
           - :ref:`late <attr-late>`

   limit
      Limits provide simple load management by limiting the number of tasks
      submitted by a specific :term:`ecflow_server`.
      Typically you either define limits on :term:`suite` level or define a separate suite to
      hold limits so that they can be used by multiple suites.

      Setting limits on a separate suite,  has the benefit that by setting the limit value to zero, you can control task submission over a number of suites.

      .. code-block:: shell
         :caption: Limits

         suite suiteName
            limit sg1  10
            limit mars 10
         endsuite

      The limits are used in conjunction with :term:`inlimit`.

      The limit max value can be changed on the command line:

      .. code-block:: shell

         ecflow_client --alter change limit_max <limit-name> <new-limit-value> <path-to-limit>
         ecflow_client --alter change limit_max limit 2 /suite

      It can also be changed in python:

      .. code-block:: python

         import ecflow

         try:
            ci = ecflow.Client()
            ci.alter("/suite","change","limit_max","limit", "2")
         except RuntimeError, e:
            print("Failed: " + str(e))

      And in Rust:

      .. code-block:: rust

         let mut client = ecflow::Client::new()?;
         client.alter(["/suite"], "change", "limit_max", "limit", "2")?;

      The limit value, i.e. the number of tokens currently consumed, can be changed in the same way:

      .. code-block:: shell

         ecflow_client --alter change limit_value <limit-name> <new-value> <path-to-limit>
         ecflow_client --alter change limit_value limit 2 /suite

      A limit value that no longer reflects the nodes being limited, for example after a node has
      been forced into a state, can be recovered by using the special value ``reset``. This
      re-synchronises the limit with the nodes that are currently consuming it, i.e. the value and
      the consumed paths of the limit are recomputed from the nodes that are currently
      :term:`submitted` or :term:`active`.

      .. code-block:: shell

         ecflow_client --alter change limit_value limit reset /suite

      Note that the recomputed value is allowed to exceed the limit max value, in which case the
      excess is reported by :term:`ecflow_ui` as additional consumed tokens.

      See also:

      .. list-table::

         * - :ref:`ecflow_cli`
           - :ref:`add_cli`, :ref:`alter_cli`
         * - :ref:`python_api`
           - :py:class:`ecflow.Limit`, :py:class:`ecflow.Node.add_limit`
         * - :ref:`rust_api`
           - :ref:`Client::alter <rust_client_alter>`
         * - :ref:`grammar`
           - :ref:`limit <attr-limit>`

   manual page
      Manual pages are part of the :term:`ecf script`.

      This is to ensure that the manual page is updated when the :term:`ecf script` is updated.
      The manual page is a very important operational tool allowing you to view a description of a task,
      and possibly describing solutions to common problems.
      The :term:`pre-processing` can be used to extract the manual page from the script file and is visible in :term:`ecflow_ui`.
      The manual page is the text contained within the %manual and %end :term:`directives`.
      They can be seen using the Manual tab in the Info panel in :term:`ecflow_ui`.

      The text in the manual page in **not** included in the :term:`job file`.

      There can be multiple manual sections in the same :term:`ecf script` file. When viewed they are
      simply concatenated. It is good practice to modify the manual pages when the script changes.

      The manual page may have the %include :term:`directives`.

      Suite and families may also have a manual page. These will also be available in the GUI. Ecflow will look for a file ``<node_name>.man`` (where node_name is the name of suite or family) using a backwards search algorithm first in ECF_FILES directory, then ECF_HOME directory. Note that errors in variable pre-processing are ignored inside of a manual section. It should also be noted that for family and suite manuals, the %manual and %end directives are not strictly necessary, as the whole file is treated as a manual.

      If we have family ``/suite/big/f1``, ecFlow will search for "f1.man" in:

      .. code-block:: shell

         <ECF_FILES>/suite/big/f1.man
         <ECF_FILES>/suite/f1.man
         <ECF_FILES>/f1.man
         <ECF_HOME>/suite/big/f1.man
         <ECF_HOME>/suite/f1.man
         <ECF_HOME>/f1.man

   meter
      The purpose of a meter is to signal proportional completion of a task and to
      be able to trigger another job which is waiting on this proportional completion.

      The meter is updated by placing the --meter :term:`task command` in a :term:`ecf script`. Meters can be added to family nodes. To change the meters, in the scripts should use:

      .. code-block:: shell

          ecflow_client --alter change meter <meter_name> <new_value> /path/to/family_node/with/meter

      If the meter :term:`task command` results in a zombie, then the default action if for the server to **fob**, this allows the ecflow_client command to exit normally (i.e. without any errors). This default can be overridden by using a zombie attribute.

      See also:

      .. list-table::

         * - :ref:`ecflow_cli`
           - :ref:`meter_cli`, :ref:`add_cli`, :ref:`alter_cli`
         * - :ref:`python_api`
           - :py:class:`ecflow.Meter`, :py:class:`ecflow.Node.add_meter`
         * - :ref:`rust_api`
           - :ref:`Client::child_meter <rust_client_child_meter>`, :ref:`Client::alter <rust_client_alter>`
         * - :ref:`grammar`
           - :ref:`meter <attr-meter>`

      Meters can be referenced in :term:`trigger` and :term:`complete expression` expressions.

   mirror
      A mirror is an attribute of a local :term:`Node<node>` (typically a :term:`Task<task>`),
      and allows to synchronise with a node on a remote ecFlow server. The node synchronisation includes:

        - Node status
        - Variables (User, Generated and Inherited)
        - Meters
        - Labels
        - Events

      Notice that all synchronized Variables, including generated and inherited, become user variables on the local
      ecFlow server.

      A :term:`Node<node>` with a mirror attribute will have its status periodically
      synchronized with the :term:`status` of a node on a remote ecFlow server.
      The synchronised status and attributes can be used to trigger the execution of local nodes.

      A directly mirrored task, or a subtree containing a mirrored task or alias, can be
      replaced without the replace command's :code:`force` argument even when its remote status is active or submitted:
      it has no locally running job. An active or
      submitted unmirrored task or alias in the replaced subtree still requires force.
      Force creates USER zombies only for locally running, unmirrored tasks and aliases,
      including unmirrored children of a mirrored family or suite. A mirror on a container
      does not make its children remote mirrors.

      A new mirror cannot be added to an active or submitted task or alias, or to one with
      a tracked zombie (even if it is now queued). An active or submitted alias, or one
      with a tracked zombie, also prevents adding a mirror to its parent task.
      Reconfiguring an existing mirror is
      permitted. Removing its mirror clears the node's remote-error flag. Removing a
      mirror from a task or alias resets its status to unknown. Removing a mirror from a
      suite or family keeps its current status and leaves its children unchanged; its status
      is computed from its children again at the next status change of a child that
      propagates up the node tree. In both cases, the synchronized remote variables and
      attributes remain, so requeue alone is not sufficient for local scheduling:
      replace the node from a clean local definition before running it. Replacing a mirrored node with an unmirrored definition makes
      the replacement an ordinary local node.
      Explicit local job submission (including run and edited-script submission) is
      rejected while the task or alias directly carries a mirror, and for an alias
      whose parent task carries one. Creating a local edited-script alias under a
      mirrored task is also rejected because it would inherit synchronized remote variables.
      Before upgrading an existing server where a mirror was attached after a local job
      started, the server administrator must reset that node: historical job origins are
      not detected automatically.

      .. note::

        Synchronised tasks don't need to be provided with :code:`.ecf` files
        on the local ecFlow server, as the execution of a :term:`Task<task>`
        with a mirror attribute does not happen under the responsibility of the
        local ecFlow server.

        Operations to execute synchronised Tasks have been disabled from the :term:`ecflow_ui`.

      .. warning::

        It is highly discouraged to mirror entities within the same server
        (e.g. a suite mirrors a task from another suite living in the same server).
        as this may lead to undesired behaviour, including deadlocks.

      `Only one mirror attribute is allowed per node`, and none on a node with an
      :term:`aviso` attribute. Each attribute is
      defined by the following options:

        - :code:`name`, an identifier
        - :code:`remote_path`, the path of the node on the remote ecFlow server
        - :code:`remote_host`, the remote ecFlow server host
        - :code:`remote_port`, the remote ecFlow server port
        - :code:`ssl`, to connect to the ecFlow server using SSL
        - :code:`polling`, the value (in seconds) used to periodically contact the remote ecFlow server
        - :code:`auth`, the location to the Mirror authentication credentials file
        - :code:`propagate`, to enable the propagation of the remote node state up the tree of local nodes

      .. warning::

        The minimum value allowed for :code:`polling` is 60 seconds. When a lower value is provided,
        it will be automatically reset to the minimum value.

      The value of the properties :code:`remote_host`, :code:`remote_port`, :code:`polling`,
      and :code:`auth` can be composed of :term:`Variables<variable>`. When
      these properties are not provided, the following default values are used:

        - :code:`%ECF_MIRROR_REMOTE_HOST%`, for :code:`remote_host`
        - :code:`%ECF_MIRROR_REMOTE_PORT%`, for :code:`remote_port`
        - :code:`%ECF_MIRROR_REMOTE_POLLING%`, for :code:`polling`
        - :code:`%ECF_MIRROR_REMOTE_AUTH%`, for :code:`auth`

      The following fallback values are considered when the default value is
      used but the variable is not actually defined:

        - in case :code:`%ECF_MIRROR_REMOTE_PORT%` is not defined, the fallback value is :code:`3141`
        - in case :code:`%ECF_MIRROR_REMOTE_POLLING%` is not defined, the fallback value is :code:`120` (seconds)
        - in case :code:`%ECF_MIRROR_REMOTE_AUTH%` is not defined, the fallback value is :code:`""`
          (empty string), which effectively disables Authentication

      Each mirror attribute implies that a background thread is spawned whenever
      the ecFlow server is :term:`running<server states>` (i.e. when the server is shutdown or halted the
      thread is terminated and the mirroring process is completely stopped).
      This independent background thread, responsible for polling the remote ecFlow server and periodically
      synchronise node status, uses the configuration available when the server is restarted.

      .. note::

        If any variables provinding the configuration are updated, the Mirror configuration can be
        reloaded (without restarting the Server) by issuing an Alter change command with the value
        :code:`reload` to the relevant attributes.

      The authentication credentials file is expected to be in JSON, according to the following format:

        .. code-block:: json

           {
             "username" : "<your-username>",
             "password" : "<your-password>",
           }

      Only the fields :code:`username`, and :code:`password` are required; any additional fields are ignored.

   node
      :term:`suite`, :term:`family` and :term:`task` form a hierarchy.
      Where a :term:`suite` serves as the root of the hierarchy.
      The :term:`family` provides the intermediate nodes, and the :term:`task`
      provide the leafs.

      Collectively :term:`suite`, :term:`family` and :term:`task` can be referred
      to as nodes.

      For python see :py:class:`ecflow.Node`.

   persona
      The OS account under which the server runs the job, kill and status commands of a :term:`node`
      (``ECF_JOB_CMD``, ``ECF_KILL_CMD`` and ``ECF_STATUS_CMD``), when the server enables Personas. Commands run as a
      Persona on Linux only.

      A suite, family or task holds at most one persona attribute, and an alias none. The effective Persona of a node
      is its own, otherwise that of its closest ancestor holding one; without any, its commands run as the account
      of the server.

      .. code-block:: shell

         suite s
            persona alice
            family f
               task t
                  persona bob
            endfamily
         endsuite

      See also:

      .. list-table::

         * - :ref:`python_api`
           - :py:class:`ecflow.Persona`, :py:class:`ecflow.Node.add_persona`
         * - :ref:`grammar`
           - :ref:`attr-persona`
         * - :ref:`attributes`
           - :ref:`persona`
         * - Command
           - :ref:`persona_cli`

   pre-processing
      Pre-processing takes place during :term:`job creation` and acts on :term:`directives` specified in :term:`ecf script` file.

      This involves:

         - expanding any include file :term:`directives`.  i.e similar to 'c' language pre-processing

         - removing comments and manual :term:`directives`

         - performing :term:`variable substitution`

   permissions
      The attribute that grants roles on a :term:`node` to the users it lists, e.g.

      .. code-block:: shell

         permissions [{"user": "alice", "permissions": "rwx"}]

      Each entry names a user and the letters of the roles granted (``r`` read, ``w`` write, ``x`` execute,
      ``l`` log, ``o`` owner, ``p`` permissions), optionally with ``s`` to make the entry sticky. See
      :ref:`permissions_attribute`, and :ref:`text_based_def_permissions` for its use in a :term:`suite definition`.

      Rules:

      - `Only one permissions attribute is allowed per node`, on a :term:`suite`, a :term:`family`, a :term:`task`
        or an alias.
      - The server can carry one, set in its configuration file, never by a :term:`suite definition`; the
        attributes of the nodes take effect only when the server has one.
      - The attribute of a :term:`suite` replaces the server entries; below a suite, the attributes can only
        restrict the roles inherited.

      .. list-table::

         * - :ref:`ecflow_cli`
           - :ref:`permissions_cli`
         * - :ref:`python_api`
           - :py:class:`ecflow.Permissions`, :py:meth:`ecflow.Node.add_permissions`,
             :py:meth:`ecflow.Node.delete_permissions`, :py:meth:`ecflow.Client.create_permissions`
         * - :ref:`rust_api`
           - :ref:`Client::create_permissions <rust_client_create_permissions>`,
             :ref:`Client::effective_permissions <rust_client_effective_permissions>`
         * - :ref:`grammar`
           - :ref:`permissions <attr-permissions>`

   queue
      Queues allows efficiently running jobs that are identical but vary only in the step.

      This attribute makes it possible to follow a producer(server)/consumer(tasks) pattern. Note additional task consumers can be added for load balancing.

      .. code-block:: shell

         suite test_queue
         family f1
            queue q1 001 002 003 004 005 006 007
            task t
         endfamily
         family f2
            queue q2 1 2 3 4 5 6 8 9 10
            task a
            task b
               # notice that queue name is accessible to the trigger
               trigger /test_queue/f1:q1 > 5
            task c
               trigger ../f2/a:q2 > 9
         endfamily
         endsuite

      The  :ref:`queue_cli` :term:`task command` will signal when a step is active, complete, or has aborted:

      .. code-block:: shell

         # Note: because --queue is treated like a task command(init,complete,event,label,meter,abort,wait), the task path ECF_NAME is read from the environment

         # The --queue command will search up the node hierarchy for the queue name. If not found it fails.

         step=$(ecflow_client --queue queue_name  active)                # returns first queued/aborted step from the server and makes it active, Return "NULL" for the last step.
         ecflow_client --queue queue_name complete $step                 # Tell the server that step has completed for the given queue
         ecflow_client --queue queue_name aborted  $step                 # Tell the server that step has aborted for the given queue
         no_of_aborted=$(ecflow_client --queue queue_name no_of_aborted) # returns as a string the number of aborted steps
         ecflow_client --queue queue_name reset

      The queue values can be strings, however, if they are to be used in :term:`trigger` expressions, they must be convertible to integers:

      .. code-block:: shell

         suite test_queue
            family f1
               queue q1 red orange yellow green blue indigo violet
               task t
            endfamily
         endsuite

      See also:

      .. list-table::

         * - :ref:`ecflow_cli`
           - :ref:`queue_cli`
         * - :ref:`python_api`
           - :py:class:`ecflow.Queue`, :py:class:`ecflow.Node.add_queue`
         * - :ref:`rust_api`
           - :ref:`Client::child_queue <rust_client_child_queue>`
         * - :ref:`grammar`
           - :ref:`queue <attr-queue>`


   queued
      Is a :term:`node` :term:`state`.

      After the begin command, the task **without** a :term:`defstatus` are placed into the queued state

   real clock
       A :term:`suite` using a real :term:`clock` will have its :term:`clock` matching the clock of the machine.
       Hence the :term:`date` advances by one day at midnight.

   repeat
      A repeat attribute enables the associated task to loop over a determined sequence.
      Several kinds of sequences are available, i.e. iterating over a list of strings, integers, dates, datetimes,
      or days.

      .. code-block:: shell

         repeat day [<delta>]    # only for suites
         repeat integer VARIABLE <start> <end> [<delta>]
         repeat enumerated VARIABLE <value-1> [<value-2> [... <value-N>]]
         repeat string VARIABLE <string-1> [string-2 [... string-N]]
         repeat date VARIABLE <begin> <end> [<delta>]
         repeat datelist VARIABLE <date-1> [<date-2> [... <date-N>]]
         repeat datetime VARIABLE <begin> <end> [<delta>]
         repeat datetimelist VARIABLE <instant-1> [<instant-2> [... <instant-N>]]

      The dates and times of a repeat *datetime* or *datetimelist* are in the range from ``16770921T001244`` to
      ``22620411T234716``. For a repeat *datetime*, this includes the date and time one step after the end, and a step
      is at most ``2562047:47:16`` long.

      There can only be a single repeat per :term:`node`, but several repeats can be used in combination by being
      placed at distinct levels of the suite tree.

      A repeat attribute generates a certain set of variables, depending on the repeat type. The set of variable
      typically include a variable named after the repeat itself and the value of the variable changes as the repeat
      loops. Other variables are available to access parts of the repeat value, e.g. year, month, day for a repeat date.
      These variables can be used in the :term:`ecf script` during job script generation, and for evaluation of
      :term:`trigger` and :term:`complete expression` expressions.

      For a detailed description of the generated variables for each repeat type, and for additional examples,
      see :ref:`repeat_(for_loop)` in the User Manual.

   running
      Is a :term:`ecflow_server` state. See :term:`server states`

   scheduling
      The :term:`ecflow_server` is responsible for :term:`task` scheduling.

      It will check :term:`dependencies` in the :term:`suite definition` every minute.
      If these :term:`dependencies` are free, the :term:`ecflow_server` will submit the task.
      See :term:`job creation`.

   server states
      The following tables reflects the :term:`ecflow_server` capabilities in the different states

      ================  ============   ============  ==============  ===================
      State             User Request   Task Request  Job Scheduling  Auto-Check-pointing
      ================  ============   ============  ==============  ===================
      :term:`running`      yes           yes            yes             yes
      :term:`shutdown`     yes           yes            no              yes
      :term:`halted`       yes           no             no              no
      ================  ============   ============  ==============  ===================

   shutdown
      Is a :term:`ecflow_server` state. See :term:`server states`

   state
      Each :term:`node` in :term:`suite definition`, and the :term:`ecflow_server` itself, has a state (also referred to as :term:`status`).

      The :term:`node` states are:

      - :term:`unknown`
      - :term:`queued`
      - :term:`submitted`
      - :term:`active`
      - :term:`complete`
      - :term:`aborted`.

      The :term:`ecflow_ui` reflects the node state as the background color of the box representing the node.

      The :term:`ecflow_server` states are:

      - :term:`shutdown`
      - :term:`halted`
      - :term:`running`

      The server state is reflected as the background color of the root node in :term:`ecflow_ui`

   status
      See :term:`state`

   submitted
      Is a :term:`node` :term:`state`.

      When the :term:`task` :term:`dependencies` are resolved/free the :term:`ecflow_server` places the task into a submitted state.
      However if the :term:`ECF_JOB_CMD` fails, the task is placed into the :term:`aborted` state

   suite
      A suite is an organisational entity. It is serves as the root :term:`node` in a :term:`suite definition`.
      It should be used to hold a set of jobs that achieve a common function. It can be used to hold
      user :term:`variable`\ s that are common to all of its children.

      Only a suite node can have a :term:`clock`.

      Suite generated variables:

      .. list-table::
         :widths: 20 80

         * - SUITE
           - The name of the suite
         * - ECF_TIME
           - 23:30 the current suite time
         * - TIME
           - 2330 time as integer, Can be used in a trigger expression, ideally using <=, <, >=, >
         * - YYYY
           - The year as an integer
         * - DOW
           - Day of the week, as an integer. Sunday=0,Monday=1,etc
         * - DOY
           - Day of the year, as an integer
         * - DAY
           - The days as a string, i.e. monday
         * - DD
           - Day of the month as an integer
         * - MM
           - The month as an integer
         * - MONTH
           - as a string
         * - ECF_DATE
           - YYYMMDD   year,month,day of the month as 8 digit integer
         * - ECF_JULIAN
           - The julian value of the current date (added in ecFlow 4.7.0)
         * - ECF_CLOCK
           - <day>:<month>:<day of week>:<day of year>. i.e.  Tuesday:December:2:348

      It is a collection of :term:`family`\ s, :term:`variable`\ s, :term:`repeat` and a single
      :term:`clock` definition.

      See also:

      .. list-table::

         * - :ref:`python_api`
           - :py:class:`ecflow.Suite`
         * - :ref:`grammar`
           - :ref:`suite <node-suite>`

   suite definition
      The suite definition is the hierarchical :term:`node` tree. It describes how your :term:`task`\ s run and interact. It can be built up using:

      * Ascii text file by following the rules defined in the ecFlow :ref:`grammar`. Hence any language can be used, to generate this format.

      * :ref:`python_based_suite_definition`

      Once the definition is built, it can be loaded into the :term:`ecflow_server`, and started.
      It can be monitored by :term:`ecflow_ui`

   suspended
      This value is used to configure the default state (i.e. :term:`defstatus`) of a :term:`node`.

      A :term:`node` with :term:`defstatus` set to *suspended* will, at begin/re-queue time, adopt the state
      :code:`queued` and then require an explicit resume command by the user to eventually move to
      the :code:`submitted` state (the node is effectively *suspended* in the meantime).

      A *suspended* :term:`node`, including its children, does not take part in the :term:`scheduling` until the
      node is resumed. Also, the job generation will not happen for *suspended* nodes.

      A :term:`node` can also be *suspended* using the CLI `--suspend` command or via the context menu of the :term:`ecflow_ui`.

      While a node is *suspended*, the :term:`ecflow_ui` tree view shows the *suspended* colour next to a
      narrow strip with the colour of the underlying :term:`node` state.

   task
      A task represents a job that needs to be carried out.
      It serves as a leaf :term:`node` in a :term:`suite definition`

      Only tasks can be submitted.

      A job inside a task :term:`ecf script` should generally be re-entrant
      so that no harm is done by rerunning it, since a task may be automatically
      submitted more than once if it aborts.

      See also:

      .. list-table::

         * - :ref:`python_api`
           - :py:class:`ecflow.Task`
         * - :ref:`grammar`
           - :ref:`task <node-task>`

   task command
      Task commands (sometimes called Child commands) are executed within the :term:`ecf script` files.
      The table also includes the default action (from version 4.0.4) if the task command is part of a zombie.
      'block' means the job will be held by the :term:`ecflow_client` command. Until time out, or manual/automatic intervention.

      .. list-table::
         :header-rows: 1

         * - Task Command
           - Description
           - Zombie (default action)
         * - :ref:`ecflow_client --init <init_cli>`
           - Sets the :term:`task` to the :term:`active` :term:`status`
           - block
         * - :ref:`ecflow_client --wait <wait_cli>`
           - Wait for a expression to evaluate
           - block
         * - :ref:`ecflow_client --queue <queue_cli>`
           - Update :term:`queue` step in server
           - block
         * - :ref:`ecflow_client --abort <abort_cli>`
           - Sets the :term:`task` to the :term:`aborted` :term:`status`
           - block
         * - :ref:`ecflow_client --complete <complete_cli>`
           - Sets the :term:`task` to the :term:`complete` :term:`status`
           - block
         * - :ref:`ecflow_client --event <event_cli>`
           - Set an :term:`event`
           - fob
         * - :ref:`ecflow_client --meter <meter_cli>`
           - Change a :term:`meter`
           - fob
         * - :ref:`ecflow_client --label <label_cli>`
           - Change a :term:`label`
           - fob

      The :ref:`rust_api` provides the task commands as the ``child_*`` methods of :ref:`Client <rust_client>`,
      from :ref:`Client::child_init <rust_client_child_init>` to :ref:`Client::child_complete <rust_client_child_complete>`.

      The following environment variables must be set for the task commands. ECF_HOST, :term:`ECF_NAME` , :term:`ECF_PASS` and ECF_RID. See :term:`ecflow_client`.

   time
      This defines a time dependency for a node.

      Time is expressed in the format ``[h]h:mm``. Only numeric values are allowed.

      There can be multiple time dependencies for a node,
      but overlapping times may cause unexpected results.

      .. code-block:: shell
         :caption: The task is free to run when the time is 10:00 or 11:00

         task t
            time 10:00
            time 11:00

      To define a series of times, specify the start time, end time and a time increment.
      If the start time begins with '+', times are relative to the beginning of the suite or,
      in repeated families, relative to the beginning of the repeated family.

      If the time the job takes to complete is longer than the interval a “slot” is missed,
      e.g.:

      .. code-block:: shell

         time 10:00 20:00 01:00

      If the 10:00 run takes more than an hour, the 11:00 run will never occur.

      See also:

      .. list-table::

         * - :ref:`python_api`
           - :py:class:`ecflow.Time`, :py:class:`ecflow.Node.add_time`
         * - :ref:`grammar`
           - :ref:`time <attr-time>`

   time dependencies
      This includes :term:`time`, :term:`today`, :term:`day`, :term:`date` and :term:`cron`.

      When we have multiple time dependencies on the same task, then time dependency of the same type are **or'ed** together, and **and'ed** with the different types.

      .. code-block:: shell
         :caption: This task will run on the 17th of February 2017 at 10am

         task xx
            time 10:00
            date 17.2.2017

      .. code-block:: shell
         :caption: Run task xx. at 10am and 8pm, on the 17th and 19th of February 2017, that is four times in all. Notice the task is queued in between and completes only after the last run

         task xx
            time 10:00
            time 20:00
            date 17.2.2017
            date 19.2.2017

   today
      Like :term:`time`, but If the suites begin time is **past** the time given for the "today" command the :term:`node` is free
      to run (as far as the time dependency is concerned).

      For example:

      .. code-block:: shell

         task x
            today 10:00

      If we begin or re-queue the :term:`suite` at 9.00 am, then the :term:`task` in held until 10.00 am.
      However if we begin or re-queue the suite at 11.00am, the :term:`task` is run immediately.

      No lets look at time:

      .. code-block:: shell

         task x
            time 10:00

      If we begin or re-queue the :term:`suite` at 9.00am, then the :term:`task` in held until 10.00 am.
      If we begin or re-queue the :term:`suite` at 11.00am, the :term:`task` is still held.

      If the time the job takes to complete is longer than the interval a “slot” is missed,
      e.g.:

      .. code-block:: shell

         today 10:00 20:00 01:00

      If the 10:00 run takes more than an hour, the 11:00 run will never occur.

      See also:

      .. list-table::

         * - :ref:`python_api`
           - :py:class:`ecflow.Today`
         * - :ref:`grammar`
           - :ref:`today <attr-today>`

   trigger
      Triggers defines a dependency for a :term:`task` or :term:`family`.

      There can be only one trigger dependency per :term:`node`,
      but that can be a complex boolean expression of the :term:`status` of several nodes.
      Triggers should be avoided on suites.
      A node with a trigger can only be activated when its trigger has expired.
      A trigger holds the node as long as the trigger expression evaluation returns false.

      Trigger evaluation occurs when ever the :term:`task command` communicates with the server. i.e whenever
      there is a state change in the suite definition.

      The keywords in trigger expressions are: :term:`unknown`, :term:`suspended`, :term:`complete`, :term:`queued`, :term:`submitted`, :term:`active`, :term:`aborted`
      and **clear** and **set** for :term:`event` status.

      Triggers can also reference Node attributes like :term:`event`, :term:`meter`, :term:`variable`, :term:`repeat` and generated variables.
      Trigger evaluation for node attributes uses integer arithmetic:

      - :term:`event`: has the integer value of 0(clear) and set(1)
      - :term:`meter`: values are integers hence they are used as is
      - :term:`variable`: value is converted to an integer, otherwise 0 is used. See example below
      - :term:`repeat` *string*: use the index values as integers. See example below
      - :term:`repeat` *enumerated*: use the index values as integers. See example below
      - :term:`repeat` *integer*: use the implicit integer values
      - :term:`repeat` *date*: use the date values as integers. Use of plus/minus on repeat date variable uses date arithmetic
      - :term:`repeat` *datetime*: use the date+time instant values as integers. Use of plus/minus on repeat datetime variable uses second arithmetic
      - :term:`repeat` *datetimelist*: use the date+time instant values as integers. Use of plus/minus on repeat datetimelist variable uses second arithmetic
      - :term:`limit`: the limit value is used as an integer. This allows a degree of prioritisation amongst tasks under a limit
      - :term:`late`: the value is stored in a flag, and is a simple boolean. Used to signify when a task is late.

      Here are some examples:

      .. code-block:: shell
         :caption: Trigger examples

         suite trigger_suite
            task a
               event EVENT
               meter METER 1 100 50
               edit  VAR_INT 12
               edit  VAR_STRING "captain scarlett"         # This is not convertible to an integer, if referenced will use '0'
            family f1
               edit SLEEP 2
               repeat string NAME a b c d e f              # This has values: a(0), b(1), c(3), d(4), e(5), f(6) i.e index
               family f2
                  repeat integer VALUE 5 10                # This has values: 5,6,7,8,9,10
                  family f3
                     repeat enumerated red green blue      # red(0), green(1), blue(2)
                     task t1
                        repeat date DATE 19991230 20000102 # This has values: 19991230,19991231,20000101,20000102
                  endfamily
               endfamily
            endfamily
            family f2
               task event_meter
                   trigger /suite/a:EVENT == set and /suite/a:METER >= 30
               task variable
                   trigger /suite/a:VAR_INT >= 12 and /suite/a:VAR_STRING == 0
               task repeat_string
                   trigger /suite/f1:NAME >= 4
               task repeat_integer
                   trigger /suite/f1/f2:VALUE >= 7
               task repeat_date
                   trigger /suite/f1/f2/f3/t1:DATE >= 19991231
               task repeat_date2
                   # Using plus/minus on a repeat DATE will use date arithmetic
                   # Since the starting value of DATE is 19991230, this task will run straight away
                   trigger /suite/f1/f2/f3/t1:DATE - 1 == 19991229
            endfamily
         endsuite

      What happens when we have multiple node attributes of the same name, referenced in trigger expressions?

      .. code-block:: shell
         :caption: Trigger priority when name clashes

          task foo
            event blah
            meter blah 0 200 50
            edit  blah 10
          task bar
            trigger foo:blah >= 0

      In this case ecFlow will use the following precedence:

      - :term:`event`
      - :term:`meter`
      - :term:`variable`
      - :term:`repeat`
      - generated variables
      - :term:`limit`

      Hence in the example above expression ``foo:blah >= 0`` will reference the event.

      See also:

      .. list-table::

         * - :ref:`python_api`
           - :py:class:`ecflow.Expression`, :py:class:`ecflow.Node.add_trigger`
         * - :ref:`grammar`
           - :ref:`trigger <attr-trigger>`

   unknown
      Is a :term:`node` :term:`status`.

      This is the default :term:`node` :term:`status` when a :term:`suite definition` is loaded into the :term:`ecflow_server`

   user command
      User commands are any client to server requests that are **not** :term:`task command`\ s.

   user name
      The name identifying a user: the login name of a client, or the name given with ``ECF_USER``, ``--user`` or the
      client libraries, as listed in the password files, the white list and the Permissions attributes.

      Every user name follows one model: valid UTF-8, without white space, control characters, ``#``, ``,``, ``:`` or
      ``;``, not starting with ``-``, and not ``*``. See :ref:`user_names`.

   variable
      ecFlow makes heavy use of different kinds of variables.There are several kinds of variables:

      - Environment variables: which are set in the UNIX shell before the :term:`ecFlow` starts. These control :term:`ecflow_server`, and :term:`ecflow_client`  .

      - suite definition variables: Also referred to as user variables. These control :term:`ecflow_server`, and :term:`ecflow_client` and are available for use in :term:`job file`.

      - Generated variables: These are generated within the :term:`suite definition` node tree during :term:`job creation` and are available for use in the :term:`job file`.

      Variables can be referenced in :term:`trigger` and :term:`complete expression`\ s . When used as part of a :term:`trigger` or :term:`complete expression`, the value of the
      variable should be convertible to an integer (n.b. floating point values are allowed, but will be truncated).
      It is important to notice that, when evaluating a :term:`trigger` or :term:`complete expression`, the default value 0 will be used for any variable with a non-numerical value.

      See also:

      .. list-table::

         * - :ref:`python_api`
           - :py:class:`ecflow.Node.add_variable`
         * - :ref:`grammar`
           - :ref:`variable <attr-edit>`

   variable inheritance
      When a :term:`variable` is needed at :term:`job creation` time, it is first sought in the :term:`task` itself.

      If it is not found in the :term:`task`, it is sought from the task's parent and so on, up through
      the :term:`node` levels until found.

      For any :term:`node`, there are two places to look for variables.

      Suite definition variables are looked for first, and then any generated variables.

   variable substitution
      Takes place during :term:`pre-processing` *or* command invocation.(i.e :term:`ECF_JOB_CMD`,ECF_KILL_CMD,etc)

      It involves searching each line of :term:`ecf script` file or command, for :term:`ECF_MICRO` character. typically '%'

      The text between two % character, defines a variable. i.e %VAR%

      This variable is searched for in the :term:`suite definition`.

      First the suite definition variables (sometimes referred to as user variables) are searched
      and then Repeat variable name, and finally the generated variables. If no variable
      is found then the same search pattern is repeated up the node tree.

      The value of the :term:`variable` is replaced between the % characters.

      If the micro character are not paired and an error message is written to the log file,
      and the task is placed into the :term:`aborted` state.

      If the variable is not found in the :term:`suite definition` during pre-processing then :term:`job creation` fails,
      and an error message is written to the log file, and the task is placed into the :term:`aborted` state.
      To avoid this, variables in the :term:`ecf script` can be defined as:

      .. code-block:: shell

         %VAR:replacement%

      This is similar to %VAR% but if VAR is not found in the :term:`suite definition` then 'replacement' is used.

   verify
      verify embeds, in a definition file, the number of times a :term:`node` is expected to reach a
      :term:`status`. It is used by the tests of ecFlow only, and is not part of the public interface.

      .. code-block:: shell

         verify complete:3

      See :ref:`attr-verify`.

   virtual clock
      Like :term:`real clock` until the :term:`ecflow_server` is suspended (i.e :term:`shutdown` or :term:`halted`),
      the suites :term:`clock` is also suspended.

      Hence will honour relative times in :term:`cron`, :term:`today` and :term:`time` dependencies.
      It is possible to have a combination of hybrid/real and virtual.

      More useful when we want complete adherence to time related dependencies at the expense
      being out of sync with system time.

   zombie
      Zombies are running jobs that fail authentication when communicating with the :term:`ecflow_server`

      :term:`task command`\ s like (init, event,meter, label, abort,complete) are placed in the :term:`ecf script`
      file and are used to communicate with the :term:`ecflow_server`.

      The :term:`ecflow_server` authenticates each connection attempt made by the :term:`task command`.
      Authentication can fail for a number of reasons:

         - password(ECF_PASS) supplied with the :term:`task command`, does not match the one in the :term:`ecflow_server`
         - path name(ECF_NAME) supplied with the :term:`task command`, does not locate a :term:`task` in the :term:`ecflow_server`
         - process id(ECF_RID) supplied with :term:`task command`, does not correspond with the one stored in the :term:`ecflow_server`
         - :term:`task` is already :term:`active`, but receives another init :term:`task command`
         - :term:`task` is already :term:`complete`, but receives another :term:`task command`
         - :term:`task` is already :term:`aborted`, but receives another :term:`task command`

      When authentication fails the job is considered to be a zombie.
      The :term:`ecflow_server` will keep a note of the zombie for a period of time, before it is automatically removed.
      However the removed zombie, may well re-appear. (this is because each :term:`task command` will continue
      attempting to contact the :term:`ecflow_server` for up to :term:`ECF_TIMEOUT`, 1 hour by default.
      See :term:`ecflow_client`)

      See also:

      .. list-table::

         * - :ref:`python_api`
           - :py:class:`ecflow.ZombieAttr`, :py:class:`ecflow.ZombieUserActionType`
         * - :ref:`grammar`
           - :ref:`zombie <attr-zombie>`

      There are several types of zombies see :term:`zombie type` and :py:class:`ecflow.ZombieType`

   zombie attribute
      The zombie attribute defines how a :term:`zombie` should be handled in an automated fashion.
      Very careful consideration should be taken before this attribute is added as it may hide a genuine problem.
      It can be added to any :term:`node`. But is best defined at the :term:`suite` or :term:`family` level.
      If there is no zombie attribute the default behaviour is to block the :term:`task command`.

      To add a zombie attribute in python, please see: :py:class:`ecflow.ZombieAttr`

   zombie type
      See :term:`zombie` and class :py:class:`ecflow.ZombieAttr` for further information.

      How do zombies arise.

      - Server crashed (or terminated and restarted) and the recovered check point file is out of date.
      - A task is repeatedly re-run, earlier copies will not be remembered.
      - Job sent by another ecflow_server , but which cannot talk to the original ecflow_server
      - Network glitches/network down
      - errors in script, i.e. multiple calls to init, complete
      - errors in job submission i.e. job submitted twice.

      There are several types of zombies:

      * **path**:

         - The task path cannot be found in the server, because node tree was deleted, replaced,reload, server crashed or backup server does not have node tree.
         - Jobs could have been created, via server :term:`scheduling` or by :term:`user command`\ s

      * **user**: Job is created by :term:`user commands<user command>`\ s like, rerun, re-queue. User zombies are differentiated from server(scheduled) since they are automatically created when the force option is used and we have tasks in an :term:`active` or :term:`submitted` states.

      * **ecf**: Jobs are created as part of the normal :term:`scheduling`

         - Two init commands or task complete or aborted but receives another :term:`task command`
         - Server crashed (or terminated and restarted) and the recovered :term:`check point` file is out of date.
         - A :term:`task` is repeatedly re-run, earlier copies will not be remembered.
         - Job sent by another :term:`ecflow_server`, but which cannot talk to the original :term:`ecflow_server`
         - Network glitches/network down

      * **ecf_pid**: pid mismatched, Job scheduled twice. Check submitter.
      * **ecf_passwd**: Password mismatch, PID matches, system has re-cycled PID or hacked job file?
      * **ecf_pid_passwd**: Both PID and password mismatch. Re-queue & submit of active job?

      The type of the zombie is not fixed and may change.
