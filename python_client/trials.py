import json
import util
import grpc
import franka_trial_pb2_grpc as pb2_grpc
import traceback
import logging
from parser import xml_parser
import settings
import datetime
import os
import csv
from dataclasses import asdict

def run_trial(config_file_path, trial_subject, trial_id):
    # Set up logger
    logger = logging.getLogger("haptech")
    logger.setLevel(logging.INFO)
    if logger.handlers:
        for h in list(logger.handlers):
            logger.removeHandler(h)

    # Get needed settings
    server_host = settings.get_setting("server_host")
    server_port = settings.get_setting("server_port")
    config_path = settings.get_setting("config_path")
    results_path = settings.get_setting("results_path")

    if not server_host:
        print("[ERROR] Need to specify 'server_host' in settings.json")
        return
    
    if not server_port:
        print("[ERROR] Need to specify 'server_port' in settings.json")
        return
    
    if not results_path:
        print("[ERROR] Need to specify 'results_path' in settings.json")
        return
    
    if not config_path:
        print("[ERROR] Need to specify 'config_path' in settings.json")
        return

    config = xml_parser(f"{config_path}/{config_file_path}")

    if not config.test:
        # Setup per-trial logging (console + file)
        fh = logging.FileHandler(f"{trial_id}.log", mode='w')
        fmt = logging.Formatter('%(asctime)s %(levelname)s: %(message)s')
        fh.setFormatter(fmt)
        ch = logging.StreamHandler()
        ch.setFormatter(fmt)
        logger.addHandler(fh)
        logger.addHandler(ch)

    end_conditions = config.end_conditions.conditions
    start_conditions = config.start_conditions.conditions
    
    # Get data collection config for use throughout
    device_cfg = config.data_collection.device if config.data_collection else None
    objects_cfg = config.data_collection.objects if config.data_collection else None
    scene_object_ids = sorted(obj.id for obj in config.objects if obj.type != "haptic_constraint")
    
    # Only create output files if not in test mode
    output_filestream = None
    if not config.test:
        # Create output directory structure: results_path/Subject_YYYY-MM-DD/
        current_date = datetime.datetime.now().strftime("%Y-%m-%d")
        output_folder = f"{trial_subject}_{current_date}"
        output_dir = os.path.join(results_path, output_folder)
        
        # Create the directory if it doesn't exist
        os.makedirs(output_dir, exist_ok=True)
        
        # Define file paths within the organized directory
        csv_file_path = os.path.join(output_dir, f"{trial_id}_results.csv")
        metadata_file_path = os.path.join(output_dir, f"{trial_id}_metadata.json")
        
        output_filestream = open(csv_file_path, 'w')
        
        # Build CSV header based on data collection config
        header_fields = ["t"]
        
        # If no config, collect everything (backward compatibility)
        if not device_cfg or device_cfg.position:
            header_fields.extend(["device_pos_x", "device_pos_y", "device_pos_z"])
        if not device_cfg or device_cfg.proxy_position:
            header_fields.extend(["proxy_pos_x", "proxy_pos_y", "proxy_pos_z"])
        if not device_cfg or device_cfg.force:
            header_fields.extend(["force_x", "force_y", "force_z"])
            header_fields.extend([
                "estimated_external_force_x",
                "estimated_external_force_y",
                "estimated_external_force_z",
            ])
        if not device_cfg or device_cfg.velocity:
            header_fields.extend(["device_vel_x", "device_vel_y", "device_vel_z"])
        if not device_cfg or device_cfg.angular_velocity:
            header_fields.extend(["device_ang_vel_x", "device_ang_vel_y", "device_ang_vel_z"])
        if not device_cfg or device_cfg.orientation:
            header_fields.extend(["device_quat_x", "device_quat_y", "device_quat_z", "device_quat_w"])
        
        # Add object data headers if configured
        if objects_cfg:
            for obj_id in scene_object_ids:
                if objects_cfg.position:
                    header_fields.extend([f"{obj_id}_pos_x", f"{obj_id}_pos_y", f"{obj_id}_pos_z"])
                if objects_cfg.orientation:
                    header_fields.extend([f"{obj_id}_quat_x", f"{obj_id}_quat_y", f"{obj_id}_quat_z", f"{obj_id}_quat_w"])
                if objects_cfg.contact:
                    header_fields.append(f"{obj_id}_contact")
                if objects_cfg.contact_point:
                    header_fields.extend([f"{obj_id}_contact_pt_x", f"{obj_id}_contact_pt_y", f"{obj_id}_contact_pt_z"])
                if objects_cfg.contact_normal:
                    header_fields.extend([f"{obj_id}_contact_norm_x", f"{obj_id}_contact_norm_y", f"{obj_id}_contact_norm_z"])
                if objects_cfg.penetration_depth:
                    header_fields.append(f"{obj_id}_penetration_depth")
        
        output_filestream.write(",".join(header_fields) + "\n")

    try:
        # connect to the server
        channel = grpc.insecure_channel(f"{server_host}:{server_port}")
        stub = pb2_grpc.FrankaTrialServiceStub(channel)

        # call run_trial with those values
        condition_types = [c.name for c in start_conditions]

        condition_types = [c.name for c in end_conditions]

        metadata = {
            "trial_subject": trial_subject,
            "trial_id": trial_id,
            "configuration_file": config_file_path,
            "started_at": datetime.datetime.now(),
        }
        
        # Store object IDs for consistent CSV column ordering
        if objects_cfg and config.objects:
            metadata["object_ids"] = scene_object_ids

        print("Starting trial...\n")
        util.run_trial(
            stub,
            trial_id,
            output_filestream,
            config.objects,
            config.start_conditions.conditions,
            config.end_conditions.conditions,
            config.scene_settings,
            config.data_collection,
            metadata,
        )

        metadata["ended_at"] = datetime.datetime.now()
        metadata["configuration"] = asdict(config)
        if len(scene_object_ids) != len(config.objects):
            metadata["force_definition"] = "HapTech force request including haptic constraints, before device processing"

        # Only write metadata file if not in test mode
        if not config.test:
            json.dump(metadata, open(metadata_file_path, 'w'), default=str, indent=4)
            output_filestream.close()
            output_filestream = None
            add_reaching_results(csv_file_path, metadata)
            print_trial_summary(metadata, csv_file_path, metadata_file_path)
        else:
            print_trial_summary(metadata)

        if metadata.get("nima_reaching_completed") is False:
            logger.error("Nima reaching session did not complete; inspect its events and robot error")
        else:
            logger.info("Trial '%s' completed successfully", trial_id)
        return metadata.get("nima_reaching_completed") is True
    except grpc.RpcError as e:
        code = e.code() if hasattr(e, 'code') else None
        details = e.details() if hasattr(e, 'details') else str(e)
        print(f"gRPC error: {code} - {details}")
        logger.error("gRPC error: code=%s details=%s", code, details)
        logger.exception("gRPC exception during trial")

        if prompt_retry():
            run_trial(config_file_path, trial_subject, trial_id)
        else:
            print("Trial failed. Exiting.")
    except Exception:
        print("Something went wrong.")
        logger.exception("Unhandled exception during trial")

        if prompt_retry():
            run_trial(config_file_path, trial_subject, trial_id)
        else:
            print("Trial failed. Exiting.")
    finally:
        if output_filestream:
            output_filestream.close()

def add_reaching_results(csv_path, metadata):
    import tempfile

    # Keep the latest event for each movement.
    movements = {}
    hold_completions = {}
    reach_events = metadata.get("nima_reaching_events", [])
    for event in reach_events:
        if event.get("onset_s", -1) >= 0:
            trial = event["trial"]
            movements[trial] = event
            if event.get("phase") == "feedback":
                hold_completions.setdefault(
                    trial,
                    (event["time_s"] - event["onset_s"]) * 1000,
                )

    events = sorted(movements.values(), key=lambda event: event["onset_s"])
    if not reach_events:
        return

    workspace_scale = next(
        (
            event["workspace_scale"]
            for event in reach_events
            if isinstance(event.get("workspace_scale"), (int, float))
            and 0 < event["workspace_scale"] < float("inf")
        ),
        None,
    )

    # Prepare a replacement before changing the original CSV.
    folder = os.path.dirname(os.path.abspath(csv_path))
    with tempfile.TemporaryDirectory(dir=folder) as temporary_folder:
        temporary_path = os.path.join(temporary_folder, "results.csv")

        with open(csv_path, newline="") as source:
            reader = csv.DictReader(source)
            fields = list(reader.fieldnames or [])
            for field in ("movement_time_ms", "completion_time_ms", "timing_result"):
                if field not in fields:
                    fields.append(field)

            meter_position_fields = [
                f"nima_{point}_pos_{axis}"
                for point in ("home", "target")
                for axis in "xyz"
                if f"nima_{point}_pos_{axis}" in fields
            ]
            fields.extend(f"{field}_m" for field in meter_position_fields
                          if f"{field}_m" not in fields)

            with open(temporary_path, "w", newline="") as destination:
                writer = csv.DictWriter(destination, fieldnames=fields)
                writer.writeheader()
                first_csv_time = None

                for row in reader:
                    timestamp = float(row["t"])
                    event = next(
                        (item for item in reversed(events)
                         if item["onset_s"] <= timestamp),
                        None,
                    )
                    row["movement_time_ms"] = ""
                    row["completion_time_ms"] = ""
                    row["timing_result"] = ""

                    if event:
                        completion = hold_completions.get(event["trial"])
                        if completion is not None:
                            row["completion_time_ms"] = round(completion, 3)
                        movement = event.get("movement_s", -1)
                        if movement >= 0:
                            row["movement_time_ms"] = round(movement * 1000, 3)
                        result = event.get("result", "none")
                        if result in ("good", "too_fast", "too_slow"):
                            row["timing_result"] = result

                    for field in meter_position_fields:
                        value = row.get(field)
                        row[f"{field}_m"] = (
                            float(value) / workspace_scale
                            if workspace_scale is not None and value not in (None, "")
                            else ""
                        )
                    if first_csv_time is None:
                        first_csv_time = timestamp
                    row["t"] = timestamp - first_csv_time

                    for axis in "xyz":
                        home_scene = f"nima_home_pos_{axis}"
                        target_scene = f"nima_target_pos_{axis}"

                        home_m = row.get(f"{home_scene}_m")
                        if home_m not in (None, ""):
                            for field in (f"device_pos_{axis}", f"proxy_pos_{axis}",
                                          f"{home_scene}_m", f"{target_scene}_m"):
                                value = row.get(field)
                                if value not in (None, ""):
                                    row[field] = float(value) - float(home_m)

                        scene_origin = row.get(home_scene)
                        if scene_origin not in (None, ""):
                            for field in (home_scene, target_scene):
                                value = row.get(field)
                                if value not in (None, ""):
                                    row[field] = float(value) - float(scene_origin)

                    writer.writerow(row)

        os.replace(temporary_path, csv_path)
def print_trial_summary(metadata, csv_file_path=None, metadata_file_path=None):
    # Calculate duration
    duration = metadata.get("trial_duration")
    minutes = duration // 60
    seconds = duration % 60
    duration_str = f"{minutes}m {seconds:.1f}s" if minutes > 0 else f"{seconds:.1f}s"
    
    # Table data
    table_data = [
        ("Subject", metadata.get("trial_subject", "Unknown")),
        ("Trial ID", metadata.get("trial_id", "Unknown")),
        ("Duration", duration_str),
        ("Config File", metadata.get("configuration_file", "Unknown")),
    ]
    
    # Add file paths if they exist
    if csv_file_path:
        table_data.append(("Results CSV", os.path.relpath(csv_file_path)))
    if metadata_file_path:
        table_data.append(("Metadata JSON", os.path.relpath(metadata_file_path)))

    # Calculate column widths
    max_label_width = max(len(label) for label, _ in table_data)
    max_value_width = max(len(str(value)) for _, value in table_data)
    total_table_width = max_label_width + max_value_width + 7 

    # Create the table
    print("\n" + "=" * total_table_width)
    print(" " * (total_table_width // 2 - 7) + "TRIAL SUMMARY")
    print("=" * total_table_width)

    # Print the table
    for label, value in table_data:
        print(f"│ {label:<{max_label_width}} │ {value:<{max_value_width}} │")

    print("=" * total_table_width + "\n")

def prompt_retry():
    retry = input("Something went wrong. Try again? (y/n): ")

    if len(retry) > 0 and retry.lower()[0] == "y":
        input("Restart the server, then press Enter to continue: ")
        return True

    return False
