#!/bin/bash

rsync -avz --exclude 'build/' ./ llm:/home/yomo/mub/projects/intraoral_scanner/

